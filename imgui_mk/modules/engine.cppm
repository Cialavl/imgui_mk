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

// 登记表管理平台和队列的寿命。运行中的业务实例归 Window<T>。
struct Registration {
	WindowCore native;
	const std::type_info& type;
	void* business;
	std::shared_ptr<void> retiring;
	Registration(WindowId id, std::string_view title, WindowCore* parent, ChildPlacement placement,
			const std::type_info& tag, void* object)
		: native(id, title, parent, placement), type(tag), business(object) {}
};

} // namespace wg2::detail

template<class Screen> class WindowRef;
class EngineCore;
EngineCore& engine();

// 首个成功发布的顶层窗口是主窗口。配置由引擎持有，建窗前即可设置。
class MainWindow final {
public:
	MainWindow(const MainWindow&) = delete;
	MainWindow& operator=(const MainWindow&) = delete;
	WindowCore* getWindow() const;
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
	friend class WindowCore;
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

	NodeView node() { return NodeView(this); }

	template<class Screen>
	Screen* find(WindowId id) const {
		auto* entry = lookup(id);
		return entry && entry->type == typeid(Screen) ? static_cast<Screen*>(entry->business) : nullptr;
	}

	WindowCore* getWindow(WindowId id) const;
	void quit();
	int run();

private:
	friend EngineCore& engine();
	friend const std::vector<wg2::Glyph>& wg2::fontGlyphRanges();
	friend class MainWindow;
	friend class NodeView;
	template<class> friend class Window;
	void retire(WindowId, std::shared_ptr<void>) noexcept;

	template<class Screen, class Mount>
	WindowRef<Screen> enroll(Screen& screen, std::string_view name, WindowId parent, ChildPlacement placement, Mount mount) {
		checkThread();
		auto* host = getWindow(parent);
		if (parent && !host) throw std::invalid_argument("MKUI: invalid parent window");
		if (!std::visit([](auto p) { return p.valid(); }, placement))
			throw std::invalid_argument("MKUI: invalid window placement");
		wg2::detail::RestoreContext restore;
		auto id = reserve();
		std::unique_ptr<wg2::detail::Registration> instance;
		std::string_view phase = "native host";
		try {
			instance = std::make_unique<wg2::detail::Registration>(id, name, host, placement, typeid(Screen), &screen);
			auto& w = instance->native;
			if (!w.valid()) throw std::runtime_error("window or renderer initialization failed");
			w.setAutoScaleFont(true);
			phase = "layout";
			struct DomainGuard {
				const void* previous;
				~DomainGuard() { WindowCore::Impl::setDomain(previous); }
			} domain{WindowCore::Impl::setDomain(&w)};
			const auto initialAppearance = appearanceVersion_;
			mount(w);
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
			return WindowRef<Screen>(id, std::move(poster));
		} catch (...) {
			if (instance) discard(id, std::move(instance));
			slots_[id.slot].reserved = false;
			std::throw_with_nested(std::runtime_error(std::format("MKUI {} [{}:{}] {} failed", name, id.slot, id.generation, phase)));
		}
	}
	EngineCore() = default;
	using Owned = wg2::detail::Registration;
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
	wg2::detail::WindowLoop<WindowCore::Impl> loop_;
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
	template<class> friend class WindowRef;
	using Dispatch = void (*)(WindowId, Message&&);
	Sender(WindowId id, UiPoster poster, Dispatch fn) : id_(id), poster_(std::move(poster)), dispatch_(fn) {}
	WindowId id_{};
	UiPoster poster_;
	Dispatch dispatch_{};
};

template<class Screen>
class WindowRef {
public:
	WindowRef() = default;
	WindowId id() const { return id_; }
	Screen* get() const { return engine().find<Screen>(id_); }
	explicit operator bool() const { return get() != nullptr; }
	WindowCore* getWindow() const { return engine().getWindow(id_); }
	void show() const { if (auto* w = getWindow()) w->show(); }
	void hide() const { if (auto* w = getWindow()) w->hide(); }
	void close() const { if (auto* w = getWindow()) w->close(); }
	template<class Message>
	requires requires(Screen& s, Message m) { s.onMessage(std::move(m)); }
	Sender<Message> endpoint() const {
		if (!get()) return {};
		return {id_, poster_, [](WindowId id, Message&& msg) {
			if (auto* s = engine().find<Screen>(id)) s->onMessage(std::move(msg));
		}};
	}
	void floatOut(Floating options = {}) const {
		if (auto* w = getWindow()) w->m_Impl->transition(options);
	}
	void dock(Embedded placement) const {
		if (auto* w = getWindow()) w->m_Impl->transition(placement);
	}
private:
	friend class EngineCore;
	WindowRef(WindowId id, UiPoster poster) : id_(id), poster_(std::move(poster)) {}
	WindowId id_{};
	UiPoster poster_;
};

// 唯一的窗口创建入口。组件与窗口共用 View，业务对象的生命周期由包装器控制。
template<class Screen>
class Window final {
	std::shared_ptr<Screen> object_;
	View<Screen> view_;
	WindowRef<Screen> ref_;

	void open(WindowId parent, ChildPlacement placement) {
		auto& screen = *object_;
		ref_ = engine().enroll(screen, screen.title, parent, placement, [&](WindowCore& core) {
			core.assemble(screen.layout(), view_);
			if constexpr (requires { screen.window; }) screen.window = view_;
			core.m_Impl->commit();
			if constexpr (requires { screen.init(); }) screen.init();
		});
	}
public:
	template<class... Args> requires std::constructible_from<Screen, Args...>
	explicit Window(Args&&... args) : object_(std::make_shared<Screen>(std::forward<Args>(args)...)) {
		open({}, Floating{});
	}
	template<class... Args> requires std::constructible_from<Screen, Args...>
	explicit Window(Floating options, Args&&... args)
		: object_(std::make_shared<Screen>(std::forward<Args>(args)...)) {
		open({}, options);
	}
	template<class Parent, class... Args> requires std::constructible_from<Screen, Args...>
	Window(const Window<Parent>& parent, ChildPlacement placement, Args&&... args)
		: object_(std::make_shared<Screen>(std::forward<Args>(args)...)) {
		open(parent.id(), placement);
	}
	Window(const Window&) = delete;
	Window& operator=(const Window&) = delete;
	~Window() { engine().retire(id(), std::move(object_)); }

	WindowRef<Screen> weak() const { return ref_; }
	Screen* operator->() const noexcept { return object_.get(); }
	Screen& business() { return *object_; }
	WindowId id() const { return ref_.id(); }
	explicit operator bool() const { return static_cast<bool>(ref_); }
	WindowCore& host() const { return view_.host(); }
	void show() const { ref_.show(); }
	void hide() const { ref_.hide(); }
	void close() const { ref_.close(); }
	bool visible() const { auto* w = ref_.getWindow(); return w && w->visible(); }
	void setTitle(std::string title) { view_.setTitle(std::move(title)); }
	void floatOut(Floating options = {}) { ref_.floatOut(options); }
	void dock(Embedded placement) { ref_.dock(placement); }
	template<class M> Sender<M> endpoint() const { return ref_.template endpoint<M>(); }
	template<wg2::FixedString Key>
	decltype(auto) operator[](wg2::IdTag<Key> key) const { return view_[key]; }
	decltype(auto) root() const { return view_.root(); }
};

} // namespace Mk
