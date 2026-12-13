export module mkui:engine;
import std;
import :types;
import :style;
import :window;
import :events;
import :layout;
import :backend;

export namespace Mk {

namespace wg2::detail {

struct RestoreContext {
	NativeContextHandle context = backend::GetCurrentContext();
	~RestoreContext() { backend::SetCurrentContext(context); }
};

struct OwnedWindow {
	window native;
	OwnedWindow(WindowId id, std::string_view title, window* parent, ChildPlacement placement)
		: native(id, title, parent, placement) {}
	virtual ~OwnedWindow() = default;
	virtual void* address(const std::type_info&) = 0;
	virtual void destroyScreen() noexcept = 0;
};

template<class Screen>
struct ScreenWindow final : OwnedWindow {
	using OwnedWindow::OwnedWindow;
	std::optional<Screen> screen;

	void* address(const std::type_info& type) override {
		return screen && type == typeid(Screen) ? &*screen : nullptr;
	}
	void destroyScreen() noexcept override { screen.reset(); }
};

} // namespace wg2::detail

template<class Screen> class WindowHandle;
class EngineCore;
EngineCore& engine();

// 首个成功发布的顶层窗口是主窗口。配置由引擎持有，建窗前即可设置。
class MainWindow final {
public:
	MainWindow(const MainWindow&) = delete;
	MainWindow& operator=(const MainWindow&) = delete;
	window* getWindow() const;
	const wg2::Theme& defaultTheme() const { return theme_; }
	wg2::Theme theme() const;
	wg2::Theme::Tokens palette() const { return palette_.value_or(theme_.tokens()); }
	std::span<const wg2::Glyph> extraGlyphs() const { return glyphs_; }
	void setThemeForMonitor(const wg2::Theme& theme) { setDefaultTheme(wg2::scaledForMonitor(theme)); }
	void setDefaultTheme(const wg2::Theme& theme);
	void setTheme(const wg2::Theme& theme);
	void setPalette(const wg2::Theme::Tokens& palette);
	void resetPalette();
	void setExtraGlyphs(std::span<const wg2::Glyph> ranges);
	void rescale(float fontSize);

private:
	friend class EngineCore;
	friend class window;
	MainWindow() = default;
	WindowId id_{};
	wg2::Theme theme_{};
	std::optional<wg2::Theme::Tokens> palette_;
	std::vector<wg2::Glyph> glyphs_;
};

// 所有注册表操作均在 UI 线程执行。端点只持有队列的弱引用和代次。
class EngineCore {
public:
	EngineCore(const EngineCore&) = delete;
	EngineCore& operator=(const EngineCore&) = delete;
	~EngineCore();
	MainWindow& mainWindow() { checkThread(); return mainWindow_; }

	template<class Screen>
	[[nodiscard]] WindowHandle<Screen> create(std::string name, int width = 960, int height = 640) {
		return make<Screen>(std::move(name), {}, Floating{}.size(width, height));
	}
	NodeView node() { return NodeView(this); }

	template<class Screen>
	Screen* find(WindowId id) const {
		auto* entry = lookup(id);
		return entry ? static_cast<Screen*>(entry->address(typeid(Screen))) : nullptr;
	}

	window* getWindow(WindowId id) const;
	void quit();
	int run();

private:
	friend EngineCore& engine();
	friend const std::vector<wg2::Glyph>& wg2::fontGlyphRanges();
	friend class MainWindow;
	friend class NodeView;
	template<class> friend class WindowHandle;
	template<class Screen>
	WindowHandle<Screen> make(std::string name, WindowId parent, ChildPlacement placement) {
		static_assert(std::constructible_from<Screen, window&>, "MKUI requires explicit T(Mk::window&)");
		checkThread();
		auto* host = getWindow(parent);
		if (parent && !host) throw std::invalid_argument("MKUI: invalid parent window");
		if (!std::visit([](auto p) { return p.valid(); }, placement))
			throw std::invalid_argument("MKUI: invalid window placement");
		wg2::detail::RestoreContext restore;
		auto id = reserve();
		std::unique_ptr<wg2::detail::ScreenWindow<Screen>> instance;
		std::string_view phase = "native host";
		try {
			instance = std::make_unique<wg2::detail::ScreenWindow<Screen>>(id, name, host, placement);
			auto& w = instance->native;
			if (!w.valid()) throw std::runtime_error("window or renderer initialization failed");
			w.setAutoScaleFont(true);
			phase = "constructor";
			struct DomainGuard {
				const void* previous;
				~DomainGuard() { window::Impl::setDomain(previous); }
			} domain{window::Impl::setDomain(&w)};
			const auto initialAppearance = appearanceVersion_;
			instance->screen.emplace(w);
			phase = "mount";
			w.m_Impl->commit();
			if (w.shouldClose()) throw std::runtime_error("closed during initialization");
			// 构造期直接修改 mainWindow() 时，本窗口还未加入注册表。
			if (initialAppearance != appearanceVersion_) {
				w.m_Impl->refreshTheme();
				w.m_Impl->refreshGlyphs();
				w.m_Impl->requestRescale(w.theme().fontSize);
			}
			phase = "publish";
			auto poster = w.poster();
			publish(id, parent, instance.get());
			slots_[id.slot].owner = std::move(instance);
			slots_[id.slot].reserved = false;
			return WindowHandle<Screen>(id, std::move(poster));
		} catch (...) {
			if (instance) discard(id, std::move(instance));
			slots_[id.slot].reserved = false;
			std::throw_with_nested(std::runtime_error(std::format("MKUI {} [{}:{}] {} failed", name, id.slot, id.generation, phase)));
		}
	}
	EngineCore() = default;
	using Owned = wg2::detail::OwnedWindow;
	struct Slot {
		std::uint64_t generation = 0;
		bool reserved{};
		std::unique_ptr<Owned> owner;
	};
	void checkThread() const;
	Owned* lookup(WindowId id) const;
	WindowId reserve();
	void bindLifetime(WindowId, Owned*);
	void discard(WindowId, std::unique_ptr<Owned>);
	void publish(WindowId, WindowId, Owned*);
	enum class Change { Theme, ThemeAndSize, Size, Palette, Glyphs };
	void appearanceChanged(Change change);
	MainWindow mainWindow_;
	std::uint64_t appearanceVersion_{};
	bool quitting_{};
	wg2::detail::WindowLoop<window::Impl> loop_;
	std::vector<Slot> slots_;
	const std::thread::id uiThread_ = std::this_thread::get_id();
};

template<class Message>
class Sender {
public:
	Sender() = default;
	[[nodiscard]] bool post(Message value) const noexcept {
		if (!dispatch_) return false;
		try {
			return poster_.post([id = id_, deliver = dispatch_, message = std::move(value)]() mutable {
				deliver(id, std::move(message));
			});
		} catch (...) { return false; }
	}
private:
	template<class> friend class WindowHandle;
	using Dispatch = void (*)(WindowId, Message&&);
	Sender(WindowId id, UiPoster poster, Dispatch fn) : id_(id), poster_(std::move(poster)), dispatch_(fn) {}
	WindowId id_{};
	UiPoster poster_;
	Dispatch dispatch_{};
};

template<class Screen>
class WindowHandle {
public:
	WindowHandle() = default;
	WindowId id() const { return id_; }
	Screen* get() const { return engine().find<Screen>(id_); }
	explicit operator bool() const { return get() != nullptr; }
	window* getWindow() const { return engine().getWindow(id_); }
	void show() const { if (auto* w = getWindow()) w->show(); }
	void hide() const { if (auto* w = getWindow()) w->hide(); }
	void requestClose() const { if (auto* w = getWindow()) w->requestClose(); }
	template<class Message>
	requires requires(Screen& s, Message m) { s.onMessage(std::move(m)); }
	Sender<Message> endpoint() const {
		if (!get()) return {};
		return {id_, poster_, [](WindowId id, Message&& msg) {
			if (auto* s = engine().find<Screen>(id)) s->onMessage(std::move(msg));
		}};
	}
	template<class Child>
	[[nodiscard]] WindowHandle<Child> createChild(std::string title, ChildPlacement placement) const {
		if (!get()) throw std::invalid_argument("MKUI: invalid parent window");
		return engine().make<Child>(std::move(title), id_, placement);
	}
	void floatOut(Floating options = {}) const {
		if (auto* w = getWindow()) w->m_Impl->transition(options);
	}
	void dock(Embedded placement) const {
		if (auto* w = getWindow()) w->m_Impl->transition(placement);
	}
private:
	friend class EngineCore;
	WindowHandle(WindowId id, UiPoster poster) : id_(id), poster_(std::move(poster)) {}
	WindowId id_{};
	UiPoster poster_;
};

} // namespace Mk
