export module mkui:window;
import std;
import :types;
import :backend;
import :style;
import :widget;
import :layout;
import :events;

// ============ 窗口层：window 共享句柄 / 引擎循环 / 主窗口组件 / 控件树上下文 ============
//
// 原生状态（GLFW 窗口、渲染上下文、字体图集、帧统计）全部藏在 window::Impl 的 pimpl
// 后面，实现在 src/window_impl.cpp；本文件公开签名不出现任何原生类型。
// 引擎模板 mkui<WindowT> 只通过 Impl 的窄操作驱动窗口（render/shouldClose/activateContext
// /requestTheme/...）；测试里的最小契约假窗口没有这些成员时走 if constexpr 的编译期分支，
// 保持原来的「每轮渲染/轮询」语义。

export namespace Mk {

// ============ 窗口位置/尺寸状态（持久化用；纯数据 + 文本序列化，可离线测试） ============
struct WindowLayout {
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
	bool maximized = false;
};

inline bool saveWindowLayout(const std::string& path, const WindowLayout& layout) {
	std::ofstream f(path);
	if (!f) return false;
	f << layout.x << ' ' << layout.y << ' ' << layout.width << ' '
	  << layout.height << ' ' << (layout.maximized ? 1 : 0) << '\n';
	return static_cast<bool>(f);
}

inline bool loadWindowLayout(const std::string& path, WindowLayout& out) {
	std::ifstream f(path);
	if (!f) return false;
	int maximized = 0;
	if (!(f >> out.x >> out.y >> out.width >> out.height >> maximized)) return false;
	out.maximized = maximized != 0;
	// 全 0 / 非法宽高视为「无有效布局」（例如窗口销毁后才保存导致的坏文件）
	if (out.width <= 0 || out.height <= 0) return false;
	return true;
}

// ============ 窗口：共享句柄 ============
class window {
public:
	// 窗口实际状态（原生窗口句柄 + 渲染上下文）。window 是共享句柄：
	// 引擎与调用方共同持有 Impl；close() 会立即销毁原生窗口与上下文，
	// 但 Impl 对象本身存活到最后一个 shared_ptr 释放（释放时再次 close() 为空操作）。
	//
	// Impl 公开只为让引擎模板 mkui<WindowT> 与 window 成员函数调用窄操作；
	// 它的定义（含原生状态类型）全部在实现单元里，使用方看不到也碰不到。
	class Impl {
	public:
		Impl();
		~Impl();
		Impl(const Impl&) = delete;
		Impl& operator=(const Impl&) = delete;

		// 建窗（window 构造调用）：GLFW/GLAD/渲染后端初始化失败时保持无效状态，
		// 由调用方用 valid() 判断并安全早退。
		void create(std::string_view title, int width, int height);

		// —— 引擎（mkui<WindowT>）需要的窄操作 ——
		void render();
		bool shouldClose() const;
		void close();
		bool visible() const;
		bool minimized() const;
		bool needsFrame() const;
		double frameLimitSeconds() const;
		float fontSize() const;
		void requestTheme(const wg2::Theme& theme);
		void requestRescale(float fontSize);
		void activateContext();                      // 切到本窗口的渲染上下文（无上下文时无操作）
		Mk::wg2::NativeContextHandle context() const;    // 原生上下文（仅实现/测试适配层用）

		// —— window 成员函数使用（按需加的窄操作，原生细节全部封装在实现单元） ——
		bool valid() const;
		std::uintptr_t nativeWindowHandle() const;   // 原生窗口句柄（关闭后为 0；只作诊断/打印）
		unsigned long long frameIndex() const;
		// —— 窗口级内容布局（直接子项管理，实现见 src/window_impl.cpp） ——
		void addLayoutItem(const wg2::BorrowedWidget& widget, const wg2::Placement& placement,
			bool explicitPlacement);
		void setLayoutPlacement(const void* object, const wg2::Placement& placement, bool explicitPlacement);
		bool removeLayoutItem(const void* object);
		void setCentralLayoutItem(const wg2::BorrowedWidget& widget, int padMode, float padX, float padY);
		void setColumnLayout(float spacing);
		void setRowLayout(float spacing);
		void setOverlayLayout();
		void setAnchorLayout();
		void setLayoutPadding(const wg2::Insets& insets);
		wg2::Rect contentRect() const;
		void setTheme(const wg2::Theme& theme);
		void addShortcut(wg2::Key key, std::function<void()> fn, bool ctrl, bool shift, bool alt);
		void addAuxFont(float scale, wg2::FontHandle* out);
		wg2::FontHandle auxFont(std::size_t index) const;
		void setFontLoader(std::function<bool(float)> loader);
		void setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources);
		void setAutoScaleFont(bool on);
		void setOnClose(std::function<void()> fn);
		void addFrameFn(std::function<void()> fn);
		void addFileWatcher(std::function<bool()> watcher);
		void setDropFn(std::function<void(std::vector<std::string>)> fn);
		void addChild(std::shared_ptr<Impl> child);
		void show();
		void hide();
		void requestClose();
		void setCloseHides(bool on);
		void setVsync(bool on);
		void setFrameLimit(float fps);
		float frameLimit() const;
		bool continuousRendering() const;
		void setContinuousRendering(bool on);
		void wake();
		WindowLayout layoutState() const;
		bool layoutReachable(const WindowLayout& layout) const;
		void centerOnPrimaryMonitor();
		void restoreLayout(const WindowLayout& layout);

	private:
		struct State;              // 原生状态（GLFW/渲染上下文/字体/帧统计），定义在实现单元
		std::unique_ptr<State> m_State;
	};

	window(const char* title, int width, int height);

	// 拷贝 = 复制共享句柄（同一窗口）；引擎与调用方随后都可用
	window(const window&) = default;
	window& operator=(const window&) = default;
	window(window&&) noexcept = default;
	window& operator=(window&&) noexcept = default;

	// 补注册进指定引擎：WindowT 为派生类时，MainWindow<WindowT> 的引擎是 mkui<WindowT>，
	// 而构造函数只注册了 mkui<Mk::window>（兼容旧入口），由此补一次（是否重复由调用方用 if constexpr 判断）
	template<typename Engine>
	void registerTo(Engine& engine) const {
		if (m_Impl) engine.Registration(m_Impl);
	}

	// ============ 窗口级直接子项布局（docs/wg2/window-layout-requirements.md） ============
	// 窗口测量并排列自己的直接子项；控件对象归应用所有，窗口只借用地址（须地址稳定、寿命覆盖挂载期）。
	// 默认纵向布局；单子项获得整个内容区；重复添加同一对象保留原位置与参数。

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void addWidget(W& widget) {
		if (m_Impl) m_Impl->addLayoutItem(wg2::BorrowedWidget::of(widget), wg2::Placement::fill(), false);
	}

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void addWidget(W& widget, const wg2::Placement& placement) {
		if (m_Impl) m_Impl->addLayoutItem(wg2::BorrowedWidget::of(widget), placement, true);
	}

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void setPlacement(W& widget, const wg2::Placement& placement) {
		if (m_Impl) m_Impl->setLayoutPlacement(static_cast<const void*>(&widget), placement, true);
	}

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void removeWidget(W& widget) {
		if (m_Impl) m_Impl->removeLayoutItem(static_cast<const void*>(&widget));
	}

	// 中央项：首次追加，此后原位替换（新控件继承该位置的放置参数，尺寸约束取自新控件自身）。
	// 无参数版本使用窗口当前内边距；带 padX/padY 的重载显式更新四边内边距（省略 padY 取零）。
	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void setCentralWidget(W& widget) {
		if (m_Impl) m_Impl->setCentralLayoutItem(wg2::BorrowedWidget::of(widget), 0, 0.0f, 0.0f);
	}

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void setCentralWidget(W& widget, float padX) {
		if (m_Impl) m_Impl->setCentralLayoutItem(wg2::BorrowedWidget::of(widget), 1, padX, 0.0f);
	}

	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void setCentralWidget(W& widget, float padX, float padY) {
		if (m_Impl) m_Impl->setCentralLayoutItem(wg2::BorrowedWidget::of(widget), 2, padX, padY);
	}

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
		if (!loadWindowLayout(path, l)) {
			centerOnPrimaryMonitor();   // 无存档 / 坏存档：居中到主显示器工作区，保证标题栏可见
			return false;
		}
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

	// 切换本窗口主题（每窗口独立渲染上下文，可各持一套皮肤）。换肤不换字号：字体不动，几何按当前生效字号推导
	void setTheme(const wg2::Theme& theme) { if (m_Impl) m_Impl->setTheme(theme); }

	// 当前生效字号（px，自适应比例/重缩放后的实际值）；除以设计字号即当前 UI 缩放
	float fontSize() const { return m_Impl ? m_Impl->fontSize() : 0.0f; }

	// 已渲染帧数（1 起）：动画/计数类显示直接拉取，无需外部计数器
	unsigned long long frameIndex() const { return m_Impl ? m_Impl->frameIndex() : 0; }

	// —— 运行时字号自适应 API ——

	// 显式换字号：把该字号记为新的设计基线并立即生效（几何等比联动）。
	// 动态图集按需栅格化，换字号不再重建图集；任意时机可调（含 UI 回调内），下一帧生效
	void rescale(float fontSize) { if (m_Impl) m_Impl->requestRescale(fontSize); }

	// 自适应总开关（默认关，测试保持确定性）：开启后——
	//   跨屏拖动/系统缩放变化：字号与窗口尺寸同步重标定；
	//   窗口尺寸变化：按「比例 = min(宽/构造宽, 高/构造高)」无级缩放（0.70~1.60）
	void setAutoScaleFont(bool on) { if (m_Impl) m_Impl->setAutoScaleFont(on); }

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

	// 每帧逻辑：引擎在 user UI 之前分发（布局之前执行 → 本帧几何用得到新状态）。
	// 与控件树解耦：不占布局空间、不进 at<> 路径；须在 run() 前注册（回调里新增的下一帧生效）。
	void onFrame(std::function<void()> fn) {
		if (m_Impl) m_Impl->addFrameFn(std::move(fn));
	}

	// 连续渲染（关闭事件驱动）：整个窗口始终出帧，默认关。
	// 适合"整页都在动"的场景（实时监控面板 / 游戏 HUD）；单个控件或单页动画优先用
	// wg2::requestFrame()——它只在需要时续帧，动画结束自动停。
	void setContinuousRendering(bool on) { if (m_Impl) m_Impl->setContinuousRendering(on); }
	bool continuousRendering() const { return m_Impl && m_Impl->continuousRendering(); }

	// 请求下一帧（事件驱动渲染）：窗口默认只在有输入/状态变化时出帧；
	// 应用层在异步任务完成、定时器到期等「非输入引起的变化」后调用它，界面才会刷新。
	void requestFrame() { if (m_Impl) m_Impl->wake(); }

	// 文件对话框托管：引擎每帧 poll（dlg 须与 run() 同寿），完成即回调结果路径
	template<typename Dlg>
	void watchFileDialog(Dlg& dlg, std::function<void(std::string)> onDone) {
		if (m_Impl) {
			m_Impl->addFileWatcher([&dlg, fn = std::move(onDone)]() mutable -> bool {
				std::string path;
				if (!dlg.poll(path)) return false;
				fn(std::move(path));
				return true;
			});
		}
	}

	// 显示窗口（创建即可见；窗口被隐藏后可重新显示）
	void show() { if (m_Impl) m_Impl->show(); }

	// 隐藏窗口（show() 可重新显示）
	void hide() { if (m_Impl) m_Impl->hide(); }

	// 窗口当前是否可见（隐藏后 show() 可恢复）
	bool visible() const { return m_Impl && m_Impl->visible(); }

	// 建窗是否成功（GLFW/GLAD 初始化失败或已 close() 时为 false：
	// false 时所有窗口 API 安全空转、窗口不注册进引擎，应用应跳过 UI 启动流程）
	bool valid() const { return m_Impl && m_Impl->valid(); }

	// 原生窗口句柄（关闭后为 0）。只是诊断/打印用；需要原生操作时由窗口实现内部完成
	std::uintptr_t nativeWindowHandle() const { return m_Impl ? m_Impl->nativeWindowHandle() : 0; }

	// 关闭前回调（窗口销毁前调用一次；保存窗口布局等需要句柄的场景用）
	void onClose(std::function<void()> fn) { if (m_Impl) m_Impl->setOnClose(std::move(fn)); }

	// 请求关闭（不立即销毁）：下一轮引擎循环才真正关闭并清理，帧内调用安全
	void requestClose() { if (m_Impl) m_Impl->requestClose(); }

	// X 按钮语义：true = 只隐藏（检查器/否决模式），false = 默认请求关闭
	void setCloseHides(bool on) { if (m_Impl) m_Impl->setCloseHides(on); }

	// 子窗口挂载到父窗口：父窗口关闭 → 子窗口跟随关闭；子窗口点 X = 隐藏（生命周期随父）。
	// 父窗口持有子窗口的共享引用——应用侧的窗口对象可以是局部变量
	void mountChild(window& child) {
		if (m_Impl && child.m_Impl && m_Impl != child.m_Impl) m_Impl->addChild(child.m_Impl);
	}

	// 关闭窗口：真正销毁原生窗口与渲染上下文，所有共享句柄同步失效
	void close() { if (m_Impl) m_Impl->close(); }

	// 手动渲染一帧（引擎 run() 内部直接驱动 Impl::render，一般无需手动）。
	// 事件驱动后 render() 会跳过"不需要新帧"的窗口；手动调用语义是"我要一帧"，先唤醒再渲染。
	void render() {
		if (m_Impl) {
			m_Impl->wake();
			m_Impl->render();
		}
	}

	// 帧率上限（fps；<= 0 不限制，默认 = 主显示器刷新率）。
	// 垂直同步在窗口化合成/混合显卡下可能不生效，此上限是"不空转"的兜底：引擎每轮渲染后按节拍等待。
	void setFrameLimit(float fps) { if (m_Impl) m_Impl->setFrameLimit(fps); }
	float frameLimit() const { return m_Impl ? m_Impl->frameLimit() : 0.0f; }

	// 垂直同步开关（默认开）：记录状态并立即对当前渲染上下文生效，可运行时调用
	void setVsync(bool on) { if (m_Impl) m_Impl->setVsync(on); }

	bool shouldClose() const { return m_Impl && m_Impl->shouldClose(); }

private:
	std::shared_ptr<Impl> m_Impl;
};

// ============ 全局引擎模板 ============
// 按窗口类型实例化，Mk::mkui<WindowT>::RegistrationWindow() 返回引擎单例，
// 创建 WindowT 窗口时自动注册进该引擎，Mk::mkui<WindowT>::run() 运行引擎直到所有窗口关闭。
template <typename WindowT>
struct mkui {
	using ImplT = typename WindowT::Impl;

	static mkui& RegistrationWindow() {
		// 引擎单例（每种窗口类型一个，Meyers singleton）
		static mkui engine;
		return engine;
	}
	static void run() {
		auto& engine = RegistrationWindow();
		[[maybe_unused]] RunScope running(engine);   // run() 期间新注册的窗口先进 m_Pending，每轮渲染后合并
		double lastFrame = wg2::backend::Now();      // 帧率上限的节拍基准
		while (!engine.m_Windows.empty()) {
			// 轮询前兜底：若当前渲染上下文为空（如调用方在循环外手动 close 过窗口），
			// 切到任一存活窗口，避免下面 PollEvents 派发消息时
			// 存活窗口的原生回调拿到空上下文（后端无空指针保护）
			if (!wg2::backend::HasCurrentContext()) {
				switchToLiveContext(engine);
			}
			// 隐藏/最小化窗口不产生新帧：全部如此时改为带超时等待事件，避免空转吃满 CPU
			if (needsEventPoll(engine)) wg2::backend::PollEvents();
			else wg2::backend::WaitEventsTimeout(0.1);
			for (auto it = engine.m_Windows.begin(); it != engine.m_Windows.end(); ) {
				if ((*it)->shouldClose()) {
					// 真正关闭：销毁原生窗口与渲染上下文（调用方持有的句柄同步失效）
					(*it)->close();
					it = engine.m_Windows.erase(it);
					// 多窗口关键保护：close() 尾部销毁上下文会把当前上下文清空，
					// 而其它存活窗口的原生回调仍装在各自窗口上、随消息触发；
					// 必须立刻切到存活窗口的有效上下文，不留空窗期
					if (!wg2::backend::HasCurrentContext()) {
						switchToLiveContext(engine);
					}
				}
				else {
					(*it)->render();
					++it;
				}
			}
			// 本轮渲染结束后再合并循环内新建的窗口：避免遍历 m_Windows 期间 push_back 使迭代器失效
			engine.flushPending();

			// —— 帧率上限：渲染完再等，不增加输入延迟 ——
			// vsync 在窗口化合成 / 混合显卡 / 驱动设置下可能不生效（实测 swap 立即返回），
			// 此时不设上限的循环会空转到几千 fps、白烧一个核。上限默认取主显示器刷新率。
			// 等待用 WaitEventsTimeout：睡的同时继续收事件（事件队列不丢，输入延迟不变）。
			const double interval = frameIntervalSeconds(engine);
			if (interval > 0.0 && needsEventPoll(engine)) {
				const double target = lastFrame + interval;
				double now = wg2::backend::Now();
				if (now < target) {
					// 先等事件：睡的同时继续收事件，输入延迟不变
					wg2::backend::WaitEventsTimeout(target - now);
					now = wg2::backend::Now();
					if (now < target) {
						// 事件等待粒度是毫秒级且可能提前返回：剩余时间用 sleep 补齐，避免空转
						wg2::backend::SleepSeconds(target - now);
						now = wg2::backend::Now();
					}
				}
				lastFrame = now;
			}
			else {
				lastFrame = wg2::backend::Now();
			}
		}
	}

	// 目标帧间隔（秒）：取首个窗口的配置（<= 0 表示不限速）。
	// 最小契约 Impl 没有该能力 → 0（测试里的假窗口保持原来的"每轮渲染"语义）
	static double frameIntervalSeconds(const mkui& engine) {
		if constexpr (requires(const ImplT& impl) { impl.frameLimitSeconds(); }) {
			for (const auto& w : engine.m_Windows) {
				const double s = w->frameLimitSeconds();
				if (s > 0.0) return s;
			}
			return 0.0;
		}
		else {
			return 0.0;
		}
	}

	// 注册窗口：引擎与调用方共享窗口状态（shared_ptr），调用方无需 release，
	// 且初始化之后源对象仍可继续使用。
	// run() 期间（含窗口帧内回调里）新建的窗口先入 m_Pending，每轮渲染结束后合并；
	// run() 之外注册仍然立即可见
	void Registration(std::shared_ptr<ImplT> hand) {
		if (m_RunDepth > 0) m_Pending.push_back(std::move(hand));
		else m_Windows.push_back(std::move(hand));
	}

	// ===== 共享状态注册表（应用默认注册一次，全部窗口/页面经引擎取用 = 数据联动）=====
	// 类型键多槽：不同状态类型互不干扰；未注册即取用抛异常（fail-fast）
	template<typename S>
	void registerState(std::shared_ptr<S> s) {
		m_States[typeid(S)] = std::move(s);
	}
	template<typename S>
	S& state() {
		auto it = m_States.find(typeid(S));
		if (it == m_States.end()) throw std::runtime_error("mkui: state 未注册");
		return *static_cast<S*>(it->second.get());
	}

	// ===== 类型化事件通道：组件经引擎收发事件（同步派发，帧内调用安全）=====
	// 组件之间不互相持有引用：发送方 emit，接收方 on，各自管自己的数据。
	EventBus& bus() { return m_Bus; }
	static EventBus& Events() { return RegistrationWindow().bus(); }   // 组件侧便捷入口

	template<class E>
	EventSubscription on(std::function<void(const E&)> fn) { return m_Bus.on<E>(std::move(fn)); }
	template<class E>
	void emit(const E& e) { m_Bus.emit<E>(e); }

	// ===== 跨窗口联动广播（各窗口在自己帧内应用，避免跨窗口上下文切换）=====
	// requires 守卫：最小契约 Impl（render/shouldClose/close）不实例化这些路径
	template<typename T>
	void applyThemeAll(T&& t) {
		if constexpr (requires(ImplT& i, T&& v) { i.requestTheme(v); }) {
			for (auto& w : m_Windows) w->requestTheme(t);
		}
	}
	template<typename... A>
	void rescaleAll(A&&... a) {
		if constexpr (requires(ImplT& i, A&&... v) { i.requestRescale(v...); }) {
			for (auto& w : m_Windows) w->requestRescale(std::forward<A>(a)...);
		}
	}

	// 首个存活窗口的当前生效字号（无窗口或最小契约 Impl 返回 0）
	float fontSize() const {
		if constexpr (requires(const ImplT& impl) { impl.fontSize(); }) {
			for (const auto& w : m_Windows) {
				const float px = w->fontSize();
				if (px > 0.0f) return px;
			}
		}
		return 0.0f;
	}

private:
	// 把当前渲染上下文切到任一仍存活的窗口（无存活窗口则不动）。
	// 真实 window::Impl 提供 activateContext() 窄操作；最小契约假窗口没有该能力，编译期跳过
	static void switchToLiveContext(mkui& engine) {
		if constexpr (requires(ImplT& impl) { impl.activateContext(); }) {
			for (auto& w : engine.m_Windows) {
				w->activateContext();
				if (wg2::backend::HasCurrentContext()) return;
			}
		}
	}

	// 本轮是否需要主动轮询事件：
	//   有待关闭窗口（需及时清理）、或有「需要新帧」的可见窗口时为 true；
	//   全部窗口空闲时改为带超时等待事件 —— 空闲窗口不构建、不提交、不 swap，
	//   多窗口下不再每轮各抢一个 vblank（vsync 串行化是帧率被除以窗口数的根源）。
	// 假窗口类型（headless 测试：无 visible/minimized/needsFrame 契约）编译期恒为 true，
	// 保持原「每轮 poll」语义
	static bool needsEventPoll(const mkui& engine) {
		if constexpr (requires(ImplT& impl) { impl.visible(); impl.minimized(); }) {
			for (const auto& w : engine.m_Windows) {
				if (w->shouldClose()) return true;
				if (w->visible() && !w->minimized() && windowNeedsFrame(*w)) return true;
			}
			return false;
		}
		else {
			return true;
		}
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

	// run() 作用域：异常退出也能复位嵌套深度（否则后续注册会被永久挂起到 m_Pending），
	// 最外层 run() 退出时把挂起的注册并入 m_Windows，避免窗口丢失
	struct RunScope {
		explicit RunScope(mkui& engine) : m_Engine(engine) { ++engine.m_RunDepth; }
		~RunScope() {
			if (--m_Engine.m_RunDepth == 0) m_Engine.flushPending();
		}
		RunScope(const RunScope&) = delete;
		RunScope& operator=(const RunScope&) = delete;
		mkui& m_Engine;
	};

	std::vector<std::shared_ptr<ImplT>> m_Windows;
	std::vector<std::shared_ptr<ImplT>> m_Pending;   // run() 期间注册，每轮渲染后合并进 m_Windows
	int m_RunDepth = 0;                              // run() 嵌套深度（>0 时 Registration 先入 m_Pending）
	std::unordered_map<std::type_index, std::shared_ptr<void>> m_States;
	EventBus m_Bus;
};

// ============ 控件树上下文（Qt 式）============
// 框架启动时沿控件树向下传，父节点只给上下文，子节点自己初始化。
struct UiContext {
	Mk::window* window = nullptr;             // 主窗口
	Mk::window* inspectorWindow = nullptr;    // 附属窗口（由对应组件在 setup 中登记）
	Mk::EventBus* bus = nullptr;              // 事件通道
	std::function<const char*()> pageTitle;   // 当前页标题（内容区在 ready 中登记）
};

// 窗口默认尺寸 = 主显示器工作区百分比（上限 maxW×maxH）：
// 小屏不超出工作区、大屏饱满；取不到显示器信息时退回上限值。
// 原生显示器查询在实现单元里完成。
std::pair<int, int> workAreaSize(float fracW, float fracH, int maxW, int maxH);

// ============ 主窗口组件 ============
// 以模板组合（成员对象 has-a）方式包装 WindowT（默认 Mk::window），
// 创建窗口（自动注册到全局引擎）并持有源对象，window 的窗口 API 全部转发，
// 因此 MainWindow 本身即可当作窗口使用。
// S = 应用共享状态类型（默认 void = 不注册）：构造时创建并注册进引擎，
// 全部窗口/页面经 state<T>() 取用同一实例（引擎层数据联动，应用不互指窗口）。
// 组件生命周期必须覆盖 Mk::mkui<WindowT>::run()。
template <typename WindowT = window, typename S = void>
class MainWindow {
public:
	// 默认尺寸：设计尺寸 × 显示器缩放，再限制到工作区比例（传 0 用默认值）
	MainWindow(const char* title = "mkui", int width = 0, int height = 0)
		: m_Window(title, width > 0 ? width : defaultWidth(), height > 0 ? height : defaultHeight()) {
		registerToTypedEngine();   // WindowT 派生类：补注册进 mkui<WindowT>
		applyDefaults();           // 框架默认窗口能力：字号自适应 / 等宽字体 / 主题跟随
		registerStateIfAny();      // S 指定时：创建及注册一步完成
	}

	// 建窗是否成功（GLFW/GLAD 初始化失败时为 false：run()/show() 等转发安全早退）
	bool valid() const { return m_Window.valid(); }

	// 共享状态取用（转发引擎注册表；类型键多槽，未注册抛异常）
	template<typename T>
	T& state() { return mkui<WindowT>::RegistrationWindow().template state<T>(); }
	template<typename T>
	const T& state() const { return mkui<WindowT>::RegistrationWindow().template state<T>(); }

	// —— 窗口级直接子项布局（同义转发 window 的 API） ——
	void setCentralWidget(wg2::StaticWidget auto& root) { m_Window.setCentralWidget(root); }
	void setCentralWidget(wg2::StaticWidget auto& root, float padX) { m_Window.setCentralWidget(root, padX); }
	void setCentralWidget(wg2::StaticWidget auto& root, float padX, float padY) {
		m_Window.setCentralWidget(root, padX, padY);
	}
	void addWidget(wg2::StaticWidget auto& widget) { m_Window.addWidget(widget); }
	void addWidget(wg2::StaticWidget auto& widget, const wg2::Placement& placement) {
		m_Window.addWidget(widget, placement);
	}
	void setPlacement(wg2::StaticWidget auto& widget, const wg2::Placement& placement) {
		m_Window.setPlacement(widget, placement);
	}
	void removeWidget(wg2::StaticWidget auto& widget) { m_Window.removeWidget(widget); }
	void setLayout(const wg2::ColumnLayout& layout) { m_Window.setLayout(layout); }
	void setLayout(const wg2::RowLayout& layout) { m_Window.setLayout(layout); }
	void setLayout(const wg2::OverlayLayout& layout) { m_Window.setLayout(layout); }
	void setLayout(const wg2::AnchorLayout& layout) { m_Window.setLayout(layout); }
	void setPadding(const wg2::Insets& insets) { m_Window.setPadding(insets); }

	// —— 一行挂载复合界面（Qt setCentralWidget 语义）——
	// composite 约定：有 root（控件树根）；可选 setup(ctx) / ready(ctx)。
	// 框架负责：root 的父节点 = 本窗口 → 树的 setup/ready → 中央视图挂载。
	template <class Composite>
	void setContent(Composite& ui) {
		if (!valid()) return;   // 建窗失败：没有渲染上下文可挂，跳过装配（组件 setup 不执行）
		UiContext& ctx = m_UiContext;
		ctx.window = &m_Window;
		ctx.bus = &mkui<WindowT>::Events();
		wg2::attach(ui.root, m_Window);   // 复合界面的父节点 = 本窗口
		if constexpr (requires { ui.setup(ctx); }) ui.setup(ctx);   // 复合界面自己的初始化
		wg2::setupTree(ui.root, ctx);
		wg2::readyTree(ui.root, ctx);
		if constexpr (requires { ui.ready(ctx); }) ui.ready(ctx);   // 子树就绪后的处理
		setCentralWidget(ui.root);
	}

	// 跑引擎主循环（窗口已创建、内容已挂载；建窗失败时直接返回）
	void run() {
		if (!valid()) return;
		mkui<WindowT>::run();
	}

	// 显示窗口（转发到内部窗口的 show；建窗失败时无操作）
	void show() {
		if (valid()) m_Window.show();
	}

	// 隐藏窗口（转发到内部窗口的 hide）
	void hide() {
		m_Window.hide();
	}

	// 已渲染帧数（1 起）：动画/计数显示直接拉取
	unsigned long long frameIndex() const { return m_Window.frameIndex(); }

	// 关闭前回调（窗口销毁前调用一次；布局持久化用）
	void onClose(std::function<void()> fn) { m_Window.onClose(std::move(fn)); }

	bool saveLayout(const std::string& path) const { return m_Window.saveLayout(path); }
	bool loadLayout(const std::string& path) { return m_Window.loadLayout(path); }

	// 当前帧中央布局矩形（内容区 − pad 增量；须在帧内调用）
	wg2::Rect contentRect() const { return m_Window.contentRect(); }

	// 窗口是否可见 / 请求关闭 / X 按钮只隐藏（检查器模式）
	bool visible() const { return m_Window.visible(); }
	void requestClose() { m_Window.requestClose(); }
	void setCloseHides(bool on) { m_Window.setCloseHides(on); }

	// 子窗口挂载到本窗口：父关随关、子 X 隐藏（子窗口生命周期随父）
	void mountChild(window& child) { m_Window.mountChild(child); }

	// 切换窗口主题（转发到内部窗口的 setTheme；广播走本模板的引擎类型，不硬编码 Mk::window）
	void setTheme(const wg2::Theme& theme) {
		mkui<WindowT>::Events().emit(ThemeChanged{theme});   // 框架统一广播
		m_Window.setTheme(theme);
	}

	// 垂直同步开关（转发；默认开）
	void setVsync(bool on) { m_Window.setVsync(on); }

	// 帧率上限（转发；<= 0 不限制，默认 = 主显示器刷新率）
	void setFrameLimit(float fps) { m_Window.setFrameLimit(fps); }

	// 连续渲染开关（转发；默认关 = 按需出帧）
	void setContinuousRendering(bool on) { m_Window.setContinuousRendering(on); }
	float frameLimit() const { return m_Window.frameLimit(); }

	// —— 字号自适应（全量转发 window API：应用层无需 getWindow() 绕行）——
	void setFontLoader(std::function<bool(float)> loader) { m_Window.setFontLoader(std::move(loader)); }
	void setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources) {
		m_Window.setFontFallbacks(role, std::move(sources));
	}
	void addAuxFont(float scale, wg2::FontHandle* out = nullptr) { m_Window.addAuxFont(scale, out); }
	wg2::FontHandle auxFont(std::size_t index = 0) const { return m_Window.auxFont(index); }
	void setAutoScaleFont(bool on) { m_Window.setAutoScaleFont(on); }
	void rescale(float fontSize) { m_Window.rescale(fontSize); }
	float fontSize() const { return m_Window.fontSize(); }

	// —— 注册式每帧机制（转发）——
	void addShortcut(wg2::Key key, std::function<void()> fn,
		bool ctrl = false, bool shift = false, bool alt = false) {
		m_Window.addShortcut(key, std::move(fn), ctrl, shift, alt);
	}
	template<typename Dlg>
	void watchFileDialog(Dlg& dlg, std::function<void(std::string)> onDone) {
		m_Window.watchFileDialog(dlg, std::move(onDone));
	}

	// 每帧逻辑（转发）：user UI 之前分发，布局拿到的就是本帧状态
	void onFrame(std::function<void()> fn) { m_Window.onFrame(std::move(fn)); }

	// 原生窗口句柄（关闭后为 0；诊断/打印用整数，不再暴露原生指针类型）
	std::uintptr_t nativeWindowHandle() const { return m_Window.nativeWindowHandle(); }

	// 手动渲染一帧（引擎 run() 会逐帧调用，一般无需手动）
	void render() { m_Window.render(); }

	// 是否已请求关闭 / 已关闭
	bool shouldClose() const { return m_Window.shouldClose(); }

	// 关闭窗口：真正销毁原生窗口与渲染上下文
	void close() { m_Window.close(); }

	// 底层窗口对象：需要直接访问 WindowT 时使用（run() 之后仍可使用）
	WindowT& getWindow() { return m_Window; }
	const WindowT& getWindow() const { return m_Window; }

private:
	// 默认窗口尺寸：设计尺寸 × 显示器缩放，再限制到工作区比例
	static int defaultWidth() {
		const float dpi = wg2::dpiScale();
		const auto [w, h] = workAreaSize(0.75f, 0.8f,
			static_cast<int>(1440.0f * dpi), static_cast<int>(880.0f * dpi));
		(void)h;
		return w;
	}
	static int defaultHeight() {
		const float dpi = wg2::dpiScale();
		const auto [w, h] = workAreaSize(0.75f, 0.8f,
			static_cast<int>(1440.0f * dpi), static_cast<int>(880.0f * dpi));
		(void)w;
		return h;
	}

	// WindowT 为派生类时：窗口基类构造只注册进 mkui<Mk::window>（兼容旧入口），
	// 而本模板的 run()/state()/Events() 走 mkui<WindowT>，故再注册到该类型引擎；
	// 默认 WindowT = Mk::window 时两者是同一引擎，用 if constexpr 跳过避免重复注册
	void registerToTypedEngine() {
		if constexpr (!std::is_same_v<WindowT, window>) {
			if (valid()) m_Window.registerTo(mkui<WindowT>::RegistrationWindow());
		}
	}

	// 框架默认窗口能力（应用可随后覆盖）
	void applyDefaults() {
		m_Window.setAutoScaleFont(true);
		m_Window.addAuxFont(0.85f);   // 等宽代码字体（×0.85 随字号联动）
		wg2::setMonoFontProvider([this] { return m_Window.auxFont(); });
		// 订阅句柄随 MainWindow 析构自动退订（避免引擎总线回调进已销毁对象）
		m_EventSubs.push_back(mkui<WindowT>::Events().on<ThemeChanged>(
			[this](const ThemeChanged& e) {
				m_Window.setTheme(e.theme);
			}));
	}

	void registerStateIfAny() {
		if constexpr (!std::is_void_v<S>) {
			m_State = std::make_shared<S>();
			mkui<WindowT>::RegistrationWindow().registerState(m_State);
		}
	}

	WindowT m_Window;
	std::shared_ptr<S> m_State;   // S=void 时为空，不参与状态注册
	UiContext m_UiContext;        // 控件树上下文（setContent 时填充，随窗口存活）
	std::vector<EventSubscription> m_EventSubs;   // 本窗口的订阅句柄（析构自动退订）
};

// ============ 框架主窗口（进程内一份，启动即由框架创建并配置）============
// 首次调用创建：标题/尺寸缺省时给默认值（设计尺寸 × 显示器缩放，限制到工作区比例），
// 并应用框架默认窗口能力：字号自适应、等宽字体（引擎 monoFont 的 provider）、主题跟随。
// 之后任何组件都从同一个入口取，不需要各自持有主窗口。
template <typename WindowT = window>
MainWindow<WindowT>& mainWindow(const char* title = nullptr, int width = 0, int height = 0) {
	static std::unique_ptr<MainWindow<WindowT>> window;
	if (!window) {
		window = std::make_unique<MainWindow<WindowT>>(title ? title : "mkui", width, height);
	}
	return *window;
}

// 启动：框架主窗口一行挂载复合界面 + 跑引擎主循环
template <class Composite, typename WindowT = window>
void runUi(Composite& ui) {
	auto& main = mainWindow<WindowT>();
	main.setContent(ui);
	main.run();   // 走 MainWindow::run：建窗失败时安全早退
}

} // namespace Mk
