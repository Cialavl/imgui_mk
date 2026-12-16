export module mkui:window;
import std;
import :types;
import :backend;
import :style;
import :widget;
import :layout;
import :events;

// 窗口由 EngineCore 管理。应用只在 UI 线程借用窗口，后台投递使用弱端点。

export namespace Mk {

// ============ 窗口位置/尺寸状态（持久化用；纯数据 + 文本序列化，可离线测试） ============
struct WindowLayout {
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
	bool maximized = false;
	bool valid() const {
		return width > 0 && height > 0 && width <= 65536 && height <= 65536
			&& x >= -1000000 && x <= 1000000 && y >= -1000000 && y <= 1000000;
	}
};

inline bool saveWindowLayout(const std::string& path, const WindowLayout& layout) {
	if (!layout.valid()) return false;
	std::ofstream f(path);
	if (!f) return false;
	f << "MKUI_WINDOW 1 " << layout.x << ' ' << layout.y << ' ' << layout.width << ' '
	  << layout.height << ' ' << (layout.maximized ? 1 : 0) << '\n';
	return static_cast<bool>(f);
}

inline bool loadWindowLayout(const std::string& path, WindowLayout& out) {
	std::ifstream f(path);
	if (!f) return false;
	std::string tag;
	int version{};
	WindowLayout value;
	if (!(f >> tag >> version >> value.x >> value.y >> value.width >> value.height >> value.maximized)
		|| tag != "MKUI_WINDOW" || version != 1 || !value.valid()
		|| !(f >> std::ws).eof()) return false;
	out = value;
	return true;
}

namespace wg2::detail {
class UiQueue;
}

// 在 UI 线程取得，按值交给生产者。句柄只弱引用投递队列，窗口资源始终由 UI 线程释放。
class UiPoster {
public:
	UiPoster() noexcept = default;

	// true 表示已入队。关闭会取消尚未开始的任务，任何线程投递都不会就地执行。
	template<class F>
	[[nodiscard]] bool post(F&& task) const noexcept {
		try {
			if (queue_.expired()) return false;
			// 空 std::function 包进 move_only_function 后也可能表现为非空。
			if constexpr (requires { { task == nullptr } -> std::convertible_to<bool>; }) {
				if (task == nullptr) return false;
			}
			return enqueue(std::move_only_function<void()>(std::forward<F>(task)));
		}
		catch (...) {
			// 包装、捕获移动或分配失败，调用方仍可从业务结果槽收取结果。
			return false;
		}
	}

private:
	friend class wg2::detail::UiQueue;
	explicit UiPoster(std::weak_ptr<wg2::detail::UiQueue> queue) noexcept : queue_(std::move(queue)) {}
	bool enqueue(std::move_only_function<void()>&& task) const;
	std::weak_ptr<wg2::detail::UiQueue> queue_;
};

namespace wg2::detail {

// 只有 enqueue 可在工作线程上执行。准备批次、执行、关闭均由 UI 线程串行驱动。
class UiQueue : public std::enable_shared_from_this<UiQueue> {
public:
	using Notify = bool (*)() noexcept;
	explicit UiQueue(Notify notify, std::size_t capacity = 4096, WindowId id = {}) : id_(id), notify_(notify), capacity_(capacity) {}
	UiPoster poster() noexcept { return UiPoster(weak_from_this()); }
	bool pending() const;
	void prepareBatch();
	bool runOne();
	void stop();

private:
	friend class Mk::UiPoster;
	using Task = std::move_only_function<void()>;
	bool enqueue(Task&& task);
	WindowId id_;
	Notify notify_;
	std::size_t capacity_, queued_{};
	mutable std::mutex mutex_;
	bool closed_ = false;
	std::list<Task> pending_;
	std::list<Task> ready_;
};

// 生产循环与注入的事件域共用重入保护。
inline thread_local bool runningUiLoop = false;

struct WindowEvents {
	static constexpr auto now = backend::Now;
	static constexpr auto poll = backend::PollEvents;
	static constexpr auto wait = backend::WaitEventsTimeout;
};

struct OwnedWindow;
} // namespace wg2::detail

enum class CloseAction { Close, Hide, Reject };
enum class PresentMode { Fifo, Mailbox, Immediate, Unknown };

struct ScalePolicy {
	bool followDpi = true;
	bool scaleWithWindow = false;
	float designFontSize = 16.f;
	float userScale = 1.f;
};

struct ClientSizeLimits {
	ClientPixels requested{}, effective{}, available{};
};

struct WindowHooks {
	std::function<CloseAction()> closeRequest;
	std::function<void()> show, hide, closing;
	std::function<void(int, int)> resize;
	std::function<void()> unmount;
	std::function<void()> released;
};

using ChildPlacement = std::variant<Embedded, Floating>;

namespace ui::detail {
// 描述的存储类型和初值写入只在装配时使用，业务代码只需保存描述对应的 View。
struct LayoutAccess {
	template<class S> using Storage = typename S::Storage;
	template<class S, class W>
	static void construct(S&& spec, W& target) {
		std::move(spec).apply(target);
	}
	template<class Specs, class Children>
	static void fill(Specs& specs, Children& children) {
		[&]<std::size_t... I>(std::index_sequence<I...>) {
			(construct(std::move(std::get<I>(specs)), std::get<I>(children)), ...);
		}(std::make_index_sequence<std::tuple_size_v<Specs>>{});
	}
};
template<class S> using Storage = LayoutAccess::Storage<S>;
} // namespace ui::detail

class window final {
	friend class NodeView;
	friend struct wg2::Chrome;
	wg2::Chrome* pendingChanges_{};
	void beginLayout() noexcept {
		while (pendingChanges_) pendingChanges_->consumeChange();
	}
	template<class> friend class WindowHandle;
	friend const std::vector<wg2::Glyph>& wg2::fontGlyphRanges();
	friend struct wg2::detail::OwnedWindow;
	class Impl : public std::enable_shared_from_this<Impl> {
	public:
		Impl();
		~Impl();
		Impl(const Impl&) = delete;
		Impl& operator=(const Impl&) = delete;

		// 建窗（window 构造调用）：原生后端初始化失败时保持无效状态，
		// 由调用方用 valid() 判断并安全早退。
		void create(window& w, std::string_view title, const std::shared_ptr<Impl>& parent, ChildPlacement placement);
		static const void* setDomain(const void* owner);
		void commit();
		void transition(ChildPlacement placement);
		void applyTransition();
		void visit(const std::function<void(NodeView)>& fn);
		std::vector<WindowId> childrenIds() const;
		void setTitle(std::string title);
		void setLayoutKey(std::string key);
		std::string saveWorkspace();
		bool restoreWorkspace(const std::string& text, bool defer);
		WindowHooks& hooks();
		CloseAction decide();
		void beginClose();
		bool embedded() const;
		bool renderable() const;

		// —— 引擎内部调度 ——
		UiPoster poster() const noexcept;
		bool hasPostedTasks() const;
		void preparePostedTasks();
		bool dispatchPostedTasks();
		void render();
		bool shouldClose() const;
		void close();
		bool visible() const;
		bool minimized() const;
		bool needsFrame() const;
		double idleDeadline() const;
		double retryDeadline() const;
		void processWindowEvents();
		void updateWindow();
		bool finishClose();

		PresentMode presentMode() const;
		double frameLimitSeconds() const;
		float fontSize() const;
		const std::vector<wg2::Glyph>& glyphRanges() const;
		void requestRescale(float fontSize);
		void activateContext();                      // 切到本窗口的渲染上下文（无上下文时无操作）
		Mk::wg2::NativeContextHandle context() const;    // 原生上下文（仅实现/测试适配层用）

		// —— window 成员函数使用（按需加的窄操作，原生细节全部封装在实现单元） ——
		bool valid() const;
		std::uintptr_t nativeWindowHandle() const;   // 原生窗口句柄（关闭后为 0；只作诊断/打印）
		unsigned long long frameIndex() const;
		// —— 窗口级内容布局（直接子项管理，实现见 src/window_impl.cpp） ——
		MountHandle mount(const wg2::BorrowedWidget&, std::optional<wg2::Placement>, std::shared_ptr<wg2::detail::LayoutContent>);
		bool replace(MountHandle, const wg2::BorrowedWidget&, std::shared_ptr<wg2::detail::LayoutContent>);
		bool remove(MountHandle);
		bool setPlacement(MountHandle, const wg2::Placement&);
		void setColumnLayout(float spacing);
		void setRowLayout(float spacing);
		void setOverlayLayout();
		void setAnchorLayout();
		void setLayoutPadding(const wg2::Insets& insets);
		wg2::Rect contentRect() const;
		void refreshTheme();
		void refreshGlyphs();
		void addShortcut(wg2::Key key, std::function<void()> fn, bool ctrl, bool shift, bool alt);
		void addAuxFont(float scale, wg2::FontHandle* out);
		wg2::FontHandle auxFont(std::size_t index) const;
		void setFontLoader(std::function<bool(float)> loader);
		void setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources);
		void setAutoScaleFont(bool on);
		void setScalePolicy(ScalePolicy);
		std::optional<ScalePolicy> scalePolicy() const;
		void setMinimumClientSize(ClientPixels);
		ClientSizeLimits clientSizeLimits() const;
		void subscribeLayout(const wg2::LayoutToken&);
		void addFrameFn(std::function<void()> fn);
		std::uint32_t dialogHost() const;
		void addFileWatcher(std::weak_ptr<std::function<void()>> watcher);
		void setDropFn(std::function<void(std::vector<std::string>)> fn);
		void addChild(std::shared_ptr<Impl> child);
		void show();
		void hide();
		void requestClose();
		void setVsync(bool on);
		void setFrameLimit(float fps);
		float frameLimit() const;
		bool continuousRendering() const;
		void setContinuousRendering(bool on);
		void wake();
		WindowLayout layoutState() const;
		bool layoutReachable(const WindowLayout& layout) const;
		void centerOnPrimaryMonitor();
		void restoreLayout(const WindowLayout& layout, std::string_view display = {});

	private:
		struct State;              // 原生状态（平台/渲染上下文/字体/帧统计），定义在实现单元
		std::unique_ptr<State> m_State;
	};

	window(WindowId, std::string_view, window* parent, ChildPlacement placement);
	WindowId id_, parent_, root_;
	EventBus events_;
	std::optional<wg2::Theme> theme_;
	std::optional<wg2::Theme::Tokens> palette_;
	std::optional<float> fontSize_;
	std::optional<std::vector<wg2::Glyph>> glyphs_;

	void close() { m_Impl->close(); }

public:
	window(const window&) = delete;
	window& operator=(const window&) = delete;

	WindowId id() const { return id_; }
	WindowId parentId() const { return parent_; }
	WindowId rootId() const { return root_; }
	bool isRoot() const { return !parent_; }
	bool embedded() const { return m_Impl->embedded(); }
	std::vector<WindowId> childrenIds() const { return m_Impl->childrenIds(); }
	NodeView node() { return NodeView(this); }
	EventBus& events() { return events_; }
	void setTitle(std::string title) { m_Impl->setTitle(std::move(title)); }
	void setLayoutKey(std::string key) { m_Impl->setLayoutKey(std::move(key)); }
	std::string saveWorkspace() const { return m_Impl->saveWorkspace(); }
	bool restoreWorkspace(const std::string& text) {
		return m_Impl->restoreWorkspace(text, wg2::detail::runningUiLoop);
	}
	void onShow(std::function<void()> fn) { m_Impl->hooks().show = std::move(fn); }
	void onHide(std::function<void()> fn) { m_Impl->hooks().hide = std::move(fn); }
	void onClosing(std::function<void()> fn) { m_Impl->hooks().closing = std::move(fn); }
	void onResize(std::function<void(int, int)> fn) { m_Impl->hooks().resize = std::move(fn); }
	void onCloseRequest(std::function<CloseAction()> fn) { m_Impl->hooks().closeRequest = std::move(fn); }

private:
	template<class S>
	typename S::View createContent(S spec, std::optional<wg2::Placement> placement, std::optional<MountHandle> replace) {
		using Root = ui::detail::Storage<S>;
		auto root = std::make_shared<Root>();
		ui::detail::LayoutAccess::construct(std::move(spec), *root);
		auto content = std::make_shared<wg2::detail::LayoutContent>();
		content->root = root;
		if constexpr (requires { Root::id.data; Root::id.size; })
			content->name = std::string_view{Root::id.data, Root::id.size};
		auto& object = wg2::detail::widgetRef(*root);
		const auto widget = wg2::BorrowedWidget::of(object);
		MountHandle slot;
		if (replace) {
			slot = *replace;
			if (!m_Impl->replace(slot, widget, content))
				throw std::invalid_argument("MKUI: invalid replacement slot");
		} else {
			slot = m_Impl->mount(widget, placement, content);
			if (!slot) throw std::logic_error("MKUI: cannot mount on closing window");
		}
		return typename S::View(*this, object, slot, content);
	}

public:
	template<class S>
	typename S::View mountLayout(S spec, std::optional<wg2::Placement> placement = {}) {
		return createContent(std::move(spec), placement, std::nullopt);
	}
	template<class S>
	typename S::View replaceLayout(MountHandle slot, S spec) {
		return createContent(std::move(spec), std::nullopt, slot);
	}
	bool removeLayout(MountHandle h) { return m_Impl->remove(h); }
	bool setPlacement(MountHandle h, const wg2::Placement& placement) { return m_Impl->setPlacement(h, placement); }

	// —— 布局策略 / 四边内边距 ——
	void setLayout(const wg2::ColumnLayout& layout) { if (m_Impl) m_Impl->setColumnLayout(layout.spacing); }
	void setLayout(const wg2::RowLayout& layout) { if (m_Impl) m_Impl->setRowLayout(layout.spacing); }
	void setLayout(const wg2::OverlayLayout&) { if (m_Impl) m_Impl->setOverlayLayout(); }
	void setLayout(const wg2::AnchorLayout&) { if (m_Impl) m_Impl->setAnchorLayout(); }
	void setPadding(const wg2::Insets& insets) { if (m_Impl) m_Impl->setLayoutPadding(insets); }

	// —— 窗口状态持久化（位置/尺寸/最大化）——
	WindowLayout layoutState() const { return m_Impl ? m_Impl->layoutState() : WindowLayout{}; }
	bool layoutReachable(const WindowLayout& l) const { return m_Impl && m_Impl->layoutReachable(l); }
	void centerOnPrimaryMonitor() { if (m_Impl) m_Impl->centerOnPrimaryMonitor(); }
	void restoreLayout(const WindowLayout& l) { if (m_Impl) m_Impl->restoreLayout(l); }

	bool saveLayout(const std::string& path) const { return saveWindowLayout(path, layoutState()); }
	bool loadLayout(const std::string& path) {
		WindowLayout l;
		if (!loadWindowLayout(path, l)) return false;
		restoreLayout(l);
		return true;
	}

	// 系统文件拖入：注册回调（路径列表）；回调在 UI 线程（事件分发）里调用
	template <class F>
	void onFilesDropped(F&& fn) {
		if (m_Impl) m_Impl->setDropFn(std::forward<F>(fn));
	}

	// 当前帧中央布局矩形（窗口局部坐标：内容区起点 + pad 增量；须在帧内调用，手动布局应用按需取）。
	// 与每帧传给控件树的 Rect 同一约定（窗口局部坐标，非屏幕坐标）。
	wg2::Rect contentRect() const { return m_Impl ? m_Impl->contentRect() : wg2::Rect{}; }

	// 主窗口修改引擎默认值。普通窗口各项独立覆盖，未设置的项始终跟随主窗口。
	bool isMain() const;
	wg2::Theme theme() const;
	wg2::Theme::Tokens palette() const;
	std::span<const wg2::Glyph> extraGlyphs() const;
	void setThemeForMonitor(const wg2::Theme& theme) { setDefaultTheme(wg2::scaledForMonitor(theme)); }
	void setDefaultTheme(const wg2::Theme& theme);  // 含初始字号
	void setTheme(const wg2::Theme& theme);         // 仅换肤，保留当前字号
	void setPalette(const wg2::Theme::Tokens& palette);
	void setExtraGlyphs(std::span<const wg2::Glyph> ranges);
	void resetTheme();
	void resetPalette();
	void resetExtraGlyphs();

	// 当前生效字号（px，自适应比例/重缩放后的实际值）；除以设计字号即当前 UI 缩放
	float fontSize() const { return m_Impl ? m_Impl->fontSize() : 0.0f; }

	// 已渲染帧数（1 起）：动画/计数类显示直接拉取，无需外部计数器
	unsigned long long frameIndex() const { return m_Impl ? m_Impl->frameIndex() : 0; }

	// —— 运行时字号自适应 API ——

	// rescale 指定下一帧的有效像素字号。显式策略下反算 userScale，不叠乘当前 DPI。
	// 动态图集按需栅格化，换字号不再重建图集；任意时机可调（含 UI 回调内），下一帧生效
	void rescale(float fontSize);
	void resetFontSize();

	// 自适应总开关（默认关，测试保持确定性）：开启后——
	//   跨屏拖动/系统缩放变化：字号与窗口尺寸同步重标定；
	//   窗口尺寸变化：按「比例 = min(宽/构造宽, 高/构造高)」无级缩放（0.70~1.60）
	void setAutoScaleFont(bool on) { if (m_Impl) m_Impl->setAutoScaleFont(on); }

	// 显式策略按窗口设置。再次调用 setAutoScaleFont 回到旧接口。
	void setScalePolicy(ScalePolicy policy) { m_Impl->setScalePolicy(policy); }
	std::optional<ScalePolicy> scalePolicy() const { return m_Impl->scalePolicy(); }
	void setMinimumClientSize(ClientPixels value) { m_Impl->setMinimumClientSize(value); }
	void clearMinimumClientSize() { setMinimumClientSize({}); }
	ClientPixels minimumClientSize() const { return clientSizeLimits().requested; }
	ClientSizeLimits clientSizeLimits() const { return m_Impl->clientSizeLimits(); }

	// 自定义字体装入链（字号 → 装入字体，返回是否成功）。设置后立即重装一次字体集（替换初始默认链）。
	// loader 须在调用方保持有效；之后重装字体都走它
	void setFontLoader(std::function<bool(float)> loader) {
		if (m_Impl && loader) m_Impl->setFontLoader(std::move(loader));
	}

	// 按顺序把字体合并到指定角色。窗口保存配置，在下一次绘制前重建字体集。
	// 传入空列表清除该角色的回退配置。路径不存在或不可读时跳过该项。
	void setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources) {
		if (m_Impl) m_Impl->setFontFallbacks(role, std::move(sources));
	}

	// 追加辅助字体（声明式传参）：默认中文链（或自定义装载器）之后按 scale×基准字号装载，
	// 装载时把句柄写回 out（可为空）；注册即重装字体集（同 setFontLoader 语义）
	void addAuxFont(float scale, wg2::FontHandle* out = nullptr) {
		if (m_Impl) m_Impl->addAuxFont(scale, out);
	}

	// 查询已装载的辅助字体（index 按 addAuxFont 注册顺序；未装载返回空句柄）
	wg2::FontHandle auxFont(std::size_t index = 0) const {
		return m_Impl ? m_Impl->auxFont(index) : wg2::FontHandle{};
	}

	// 注册式快捷键：引擎每帧轮询（修饰键精确匹配，触发即回调；须在 run() 前注册）
	void addShortcut(wg2::Key key, std::function<void()> fn,
		bool ctrl = false, bool shift = false, bool alt = false) {
		if (m_Impl) m_Impl->addShortcut(key, std::move(fn), ctrl, shift, alt);
	}

	// 订阅每个已完成的布局帧；释放最后一个令牌取消订阅。
	[[nodiscard]] wg2::LayoutToken onLayoutIssue(wg2::LayoutCallback callback, bool outline = false) {
		if (!callback) return {};
		auto token = std::make_shared<wg2::LayoutSubscription>(std::move(callback), outline);
		m_Impl->subscribeLayout(token);
		return token;
	}

	// 每帧逻辑：引擎在 user UI 之前分发（布局之前执行 → 本帧几何用得到新状态）。
	// 与控件树解耦：不占布局空间、不进 at<> 路径；须在 run() 前注册（回调里新增的下一帧生效）。
	void onFrame(std::function<void()> fn) {
		if (m_Impl) m_Impl->addFrameFn(std::move(fn));
	}

	[[nodiscard]] UiPoster poster() const noexcept { return m_Impl ? m_Impl->poster() : UiPoster{}; }

	template<class F>
	[[nodiscard]] bool post(F&& task) const noexcept {
		return poster().post(std::forward<F>(task));
	}

	// 连续渲染（关闭事件驱动）：整个窗口始终出帧，默认关。
	// 适合"整页都在动"的场景（实时监控面板 / 游戏 HUD）；单个控件或单页动画优先用
	// wg2::requestFrame()——它只在需要时续帧，动画结束自动停。
	void setContinuousRendering(bool on) { if (m_Impl) m_Impl->setContinuousRendering(on); }
	bool continuousRendering() const { return m_Impl && m_Impl->continuousRendering(); }

	// 仅 UI 线程可直接请求下一帧。后台任务持有 handle.endpoint<Message>()，
	// 通过 post(message) 唤醒界面，在 onMessage 中更新状态。
	void requestFrame() { if (m_Impl) m_Impl->wake(); }

	// 绑定逻辑窗口。每次打开时重新解析宿主，完成时投递到原窗口的队列。
	template<class Dlg, class F>
	void watchFileDialog(Dlg& dlg, F&& onDone) {
		auto host = [weak = m_Impl->weak_from_this()] {
			auto impl = weak.lock();
			return impl && !impl->shouldClose() ? impl->dialogHost() : 0u;
		};
		m_Impl->addFileWatcher(dlg.bind(poster(), std::move(host), std::forward<F>(onDone)));
	}

	// 显示窗口（初始隐藏，重复调用不重复通知）
	void show() { if (m_Impl) m_Impl->show(); }

	// 隐藏窗口（show() 可重新显示）
	void hide() { if (m_Impl) m_Impl->hide(); }

	// 窗口当前是否可见（隐藏后 show() 可恢复）
	bool visible() const { return m_Impl && m_Impl->visible(); }

	bool valid() const { return m_Impl && m_Impl->valid(); }

	// 原生窗口句柄（关闭后为 0）。只是诊断/打印用；需要原生操作时由窗口实现内部完成
	std::uintptr_t nativeWindowHandle() const { return m_Impl ? m_Impl->nativeWindowHandle() : 0; }

	// 请求关闭（不立即销毁）：下一轮引擎循环才真正关闭并清理，帧内调用安全
	void requestClose() { if (m_Impl) m_Impl->requestClose(); }

	// 帧率上限（fps；<= 0 不限制，默认 = 主显示器刷新率）。
	// 垂直同步在窗口化合成/混合显卡下可能不生效，此上限是"不空转"的兜底：引擎每轮渲染后按节拍等待。
	void setFrameLimit(float fps) { if (m_Impl) m_Impl->setFrameLimit(fps); }
	float frameLimit() const { return m_Impl ? m_Impl->frameLimit() : 0.0f; }

	// 垂直同步开关（默认开）：记录状态并立即对当前渲染上下文生效，可运行时调用
	void setVsync(bool on) { if (m_Impl) m_Impl->setVsync(on); }

	bool shouldClose() const { return m_Impl && m_Impl->shouldClose(); }

	PresentMode presentMode() const { return m_Impl ? m_Impl->presentMode() : PresentMode::Unknown; }

private:
	friend class EngineCore;
	std::shared_ptr<Impl> m_Impl;
};

namespace ui::detail {

// 视图没有根的所有权。弱标记随本次内容失效，槽位复用也不会连接到新根。
template<class Root>
class LayoutView {
	friend class Mk::window;
	Mk::window* owner_;
	Root* root_;
	MountHandle slot_;
	std::weak_ptr<wg2::detail::LayoutContent> content_;

	LayoutView(Mk::window& owner, Root& root, MountHandle slot,
			const std::shared_ptr<wg2::detail::LayoutContent>& content) noexcept
		: owner_(&owner), root_(&root), slot_(slot), content_(content) {}

	Mk::window& checked() const {
		if (!valid()) throw std::logic_error("MKUI: expired layout view");
		return *owner_;
	}
public:
	[[nodiscard]] bool valid() const noexcept {
		auto content = content_.lock();
		return content && content->live;
	}
	[[nodiscard]] Root& root() const { checked(); return *root_; }
	[[nodiscard]] MountHandle slot() const { checked(); return slot_; }

	template<wg2::FixedString Id>
	decltype(auto) operator[](wg2::IdTag<Id> key) const { return root()[key]; }

	WindowId id() const { return checked().id(); }
	WindowId parentId() const { return checked().parentId(); }
	WindowId rootId() const { return checked().rootId(); }
	bool isRoot() const { return checked().isRoot(); }
	auto childrenIds() const { return checked().childrenIds(); }
	EventBus& events() const { return checked().events(); }
	void setTitle(std::string text) const { checked().setTitle(std::move(text)); }
	void show() const { checked().show(); }
	void hide() const { checked().hide(); }
	void requestClose() const { checked().requestClose(); }
	bool visible() const { return checked().visible(); }
	void requestFrame() const { checked().requestFrame(); }
	void setFrameLimit(float hz) const { checked().setFrameLimit(hz); }
	void setContinuousRendering(bool on) const { checked().setContinuousRendering(on); }
	bool continuousRendering() const { return checked().continuousRendering(); }
	auto frameIndex() const { return checked().frameIndex(); }
	void addAuxFont(float scale) const { checked().addAuxFont(scale); }
	auto auxFont(std::size_t i = 0) const { return checked().auxFont(i); }
	void onFrame(std::function<void()> fn) const { checked().onFrame(std::move(fn)); }
	void setPadding(const wg2::Insets& pad) const { checked().setPadding(pad); }
	void setLayout(const auto& layout) const { checked().setLayout(layout); }
	auto contentRect() const { return checked().contentRect(); }
	bool setPlacement(MountHandle slot, const wg2::Placement& p) const { return checked().setPlacement(slot, p); }
	auto replaceLayout(MountHandle slot, auto spec) const { return checked().replaceLayout(slot, std::move(spec)); }
	bool removeLayout(MountHandle slot) const { return checked().removeLayout(slot); }
	void onShow(std::function<void()> fn) const { checked().onShow(std::move(fn)); }
	void onHide(std::function<void()> fn) const { checked().onHide(std::move(fn)); }
	void onClosing(std::function<void()> fn) const { checked().onClosing(std::move(fn)); }
	void onCloseRequest(std::function<CloseAction()> fn) const { checked().onCloseRequest(std::move(fn)); }
	void onResize(std::function<void(int, int)> fn) const { checked().onResize(std::move(fn)); }
};

} // namespace ui::detail

namespace wg2::detail {

// 生产环境由 EngineCore 独占。测试可注入虚拟事件源和时钟。
template<class ImplT, class EventSource = WindowEvents>
class WindowLoop {
public:
	void run() {
		if (runningUiLoop) return;
		auto& engine = *this;
		RunScope running(engine);
		while (!engine.m_Windows.empty()) {
			if (!wg2::backend::HasCurrentContext()) switchToLiveContext(engine);
			waitForEvents(engine);
			// 所有队列先划定本轮边界。关闭决定优先于已入队的动作，回调新投递留到下一轮。
			if constexpr (supportsPosting) {
				for (auto& entry : engine.m_Windows) entry.impl->preparePostedTasks();
			}
			if constexpr (requires(ImplT& w) { w.processWindowEvents(); }) {
				for (auto& entry : engine.m_Windows) entry.impl->processWindowEvents();
			}
			if constexpr (supportsPosting) {
				bool more;
				do {
					more = false;
					for (auto& entry : engine.m_Windows) {
						if (entry.impl->shouldClose()) continue;
						if constexpr (std::same_as<decltype(entry.impl->dispatchPostedTasks()), bool>)
							more |= entry.impl->dispatchPostedTasks();
						else entry.impl->dispatchPostedTasks();
					}
				} while (more);
			}
			if constexpr (requires(ImplT& w) { w.updateWindow(); }) {
				for (auto& entry : engine.m_Windows) entry.impl->updateWindow();
			}
			if constexpr (requires(ImplT& w) { w.applyTransition(); }) {
				for (auto& entry : engine.m_Windows) entry.impl->applyTransition();
			}
			for (auto it = engine.m_Windows.begin(); it != engine.m_Windows.end(); ) {
				auto& w = *it->impl;
				if (w.shouldClose()) {
					if constexpr (requires { w.finishClose(); }) {
						if (!w.finishClose()) { it->retiring = true; ++it; continue; }
					} else w.close();
					it = engine.m_Windows.erase(it);
					if (!wg2::backend::HasCurrentContext()) switchToLiveContext(engine);
					continue;
				}
				const double now = EventSource::now();
				if (canRender(w) && now >= deadline(*it)) {
					if (windowNeedsFrame(w)) it->lastFrame = now;
					w.render();
				}
				++it;
			}
			engine.flushPending();
		}
	}

	// 帧内创建的窗口到下一轮才参与调度，避免遍历期间移动容器。
	void add(std::shared_ptr<ImplT> impl) {
		(m_Running ? m_Pending : m_Windows).push_back(Entry{std::move(impl)});
	}

private:
	// 把当前渲染上下文切到任一仍存活的窗口（无存活窗口则不动）。
	// 真实 window::Impl 提供 activateContext() 窄操作；最小契约假窗口没有该能力，编译期跳过
	static void switchToLiveContext(WindowLoop& engine) {
		if constexpr (requires(ImplT& impl) { impl.activateContext(); }) {
			for (auto& w : engine.m_Windows) {
				w.impl->activateContext();
				if (wg2::backend::HasCurrentContext()) return;
			}
		}
	}

	static constexpr bool supportsPosting = requires(ImplT& w) {
		w.hasPostedTasks();
		w.preparePostedTasks();
		w.dispatchPostedTasks();
	};

	static bool canRender(ImplT& w) {
		if constexpr (requires { w.renderable(); }) return w.renderable();
		else if constexpr (requires { w.visible(); w.minimized(); }) return w.visible() && !w.minimized();
		else return true;
	}

	// 空闲和限帧共用可唤醒的等待。通知失败时最多等待一个空闲周期。
	struct Entry {
		std::shared_ptr<ImplT> impl;
		double lastFrame = -std::numeric_limits<double>::infinity();
		bool retiring = false;
	};

	static double deadline(const Entry& entry) {
		auto& w = *entry.impl;
		if (!windowNeedsFrame(w)) {
			if constexpr (requires { w.idleDeadline(); }) return w.idleDeadline();
			return std::numeric_limits<double>::infinity();
		}
		double at = 0;
		if constexpr (requires { w.frameLimitSeconds(); }) at = entry.lastFrame + w.frameLimitSeconds();
		if constexpr (requires { w.retryDeadline(); }) at = std::max(at, w.retryDeadline());
		return at;
	}

	static void waitForEvents(const WindowLoop& engine) {
		double timeout = 0.1;
		const double now = EventSource::now();
		for (const auto& entry : engine.m_Windows) {
			auto& w = *entry.impl;
			if (w.shouldClose()) {
				if constexpr (requires { w.finishClose(); }) {
					if (entry.retiring) { timeout = std::min(timeout, 0.01); continue; }
				}
				return EventSource::poll();
			}
			if constexpr (supportsPosting) {
				if (w.hasPostedTasks()) return EventSource::poll();
			}
			if (canRender(w)) {
				const double remaining = deadline(entry) - now;
				if (remaining <= 0.0) return EventSource::poll();
				timeout = std::min(timeout, remaining);
			}
		}
		// 防止亚毫秒余量被系统截成零而连续轮询。
		EventSource::wait(std::max(0.001, timeout));
	}

	// 窗口是否需要新帧：真实窗口按事件驱动（Impl::needsFrame）；
	// 最小契约 Impl 没有该能力 → 恒 true（保持测试里「每轮都渲染」的语义）
	static bool windowNeedsFrame(const ImplT& w) {
		if constexpr (requires { w.needsFrame(); }) return w.needsFrame();
		else return true;
	}

	// 合并 run() 期间新注册的窗口（在每轮窗口循环之后）
	void flushPending() {
		if (m_Pending.empty()) return;
		for (auto& w : m_Pending) m_Windows.push_back(std::move(w));
		m_Pending.clear();
	}

	// 异常退出时同步恢复重入保护，保留已创建的窗口。
	struct RunScope {
		explicit RunScope(WindowLoop& engine) : m_Engine(engine) {
			wg2::detail::runningUiLoop = true;
			engine.m_Running = true;
		}
		~RunScope() {
			wg2::detail::runningUiLoop = false;
			m_Engine.m_Running = false;
			m_Engine.flushPending();
		}
		RunScope(const RunScope&) = delete;
		RunScope& operator=(const RunScope&) = delete;
		WindowLoop& m_Engine;
	};

	std::vector<Entry> m_Windows;
	std::vector<Entry> m_Pending;   // run() 期间注册，每轮渲染后合并进 m_Windows
	bool m_Running = false;
};

} // namespace wg2::detail

// 窗口默认尺寸 = 主显示器工作区百分比（上限 maxW×maxH）：
// 小屏不超出工作区、大屏饱满；取不到显示器信息时退回上限值。
// 原生显示器查询在实现单元里完成。
std::pair<int, int> workAreaSize(float fracW, float fracH, int maxW, int maxH);

} // namespace Mk
