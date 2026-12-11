module;

// ============================================================================
// mkui:window 的实现单元：window::Impl 的原生状态（State）与全部非 inline 成员、
// Mk::window 构造函数、Mk::workAreaSize。
//
// 迁移基准（逐行对照，行为不允许简化）：
//   out/snapshot-before-modules/imgui_mk/include/imgui_mk/window.h        （1206 行）
//   out/snapshot-before-modules/imgui_mk/include/imgui_mk/windowRendereren.h（建窗初始化）
//   out/snapshot-before-modules/imgui_mk/include/imgui_mk/mkui.h         （引擎循环，已内联进 :window）
//   out/snapshot-before-modules/imgui_mk/include/Mainwindow.h            （主窗口组件的默认能力）
//
// 公开接口（modules/window.cppm）只声明窄操作；GLFWwindow/ImGuiContext/字体图集等原生状态
// 全部藏在嵌套私有类型 window::Impl::State 后面，本文件之外不可见。
//
// 头文件顺序不能随意调整：
//   * glad 必须先于 GLFW —— glad/glad.h 自己定义 __gl_h_，若反过来先包含 glfw3.h，
//     glfw 会转而 #include <GL/gl.h>，随后 glad 的
//     "OpenGL header already included" #error 直接终止编译（原 windowRendereren.h 也是 glad 在前）。
//   * windows.h 放在 ImGui/GLFW 之后（原 window.h 的顺序）；glfw3native.h 需要 windows.h 的
//     HWND 等类型，且必须在 #define GLFW_EXPOSE_NATIVE_WIN32 之后再包含。
// ============================================================================

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cstdio>    // std::printf / std::fflush / stdout：帧统计与诊断输出（沿用原 window.h 的 %格式）
#include <cstdlib>   // std::getenv / std::atof：MKUI_FRAME_STATS / MKUI_FORCE_REDRAW / MKUI_FRAME_LIMIT

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <imm.h>
#include <mmsystem.h>   // timeBeginPeriod：帧率上限的等待精度
#pragma comment(lib, "imm32.lib")
#pragma comment(lib, "winmm.lib")
#if __has_include(<GLFW/glfw3native.h>)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#define MK_HAS_GLFW_NATIVE 1
#endif
#endif

module mkui;

import std;
import :types;
import :backend;
import :style;
import :widget;
import :layout;
import :window_layout;
import :events;
import :window;

namespace Mk {

namespace {

// ============ 1ms 定时器精度（原 window.h TimerResolution）============
// Windows 默认定时器粒度约 15.6ms，glfwWaitEventsTimeout / sleep_for 的等待会被拉长到
// 下一个 tick（实测 60fps 节拍变成 22ms）。帧率上限依赖毫秒级等待，所以窗口存活期间
// 临时提高精度，全部窗口关闭后恢复。进程内引用计数，可回滚。
#ifdef _WIN32
struct TimerResolution {
	static int& refs() { static int n = 0; return n; }
	static void acquire() { if(refs()++ == 0) timeBeginPeriod(1); }
	static void release() { if(--refs() <= 0) { refs() = 0; timeEndPeriod(1); } }
};
#endif

// 帧统计辅助：从 t0 到现在经过的毫秒数（原 Impl::elapsedMs）
double elapsedMs(const std::chrono::steady_clock::time_point& t0) {
	return std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - t0).count();
}

// 当前渲染上下文作用域守卫：进入时切到指定 ImGui 上下文，离开时恢复。
// GLFW 回调由系统/GLFW 在任意窗口的消息里触发，回调内部必须显式切到自己的上下文
// （原 window.h 的 Impl::CurrentContextGuard）。
struct CurrentContextGuard {
	ImGuiContext* previous;

	explicit CurrentContextGuard(ImGuiContext* context) : previous(ImGui::GetCurrentContext()) {
		ImGui::SetCurrentContext(context);
	}
	~CurrentContextGuard() { ImGui::SetCurrentContext(previous); }

	CurrentContextGuard(const CurrentContextGuard&) = delete;
	CurrentContextGuard& operator=(const CurrentContextGuard&) = delete;
};

// ============ 建窗初始化（原 windowRendereren.h 的 Rendererengine<opengl, int>::init）============
// 只负责 GLFW + 上下文 + GLAD 引导；失败返回 nullptr，由调用方保持无效状态安全早退。
GLFWwindow* initOpenGLWindow(const char* title, int width, int height) {
	if(!glfwInit()) {
		std::fprintf(stderr, "Failed to initialize GLFW\n");
		return nullptr;
	}

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	GLFWwindow* handle = glfwCreateWindow(width, height, title, nullptr, nullptr);
	if(!handle) {
		std::fprintf(stderr, "Failed to create GLFW window\n");
		glfwTerminate();
		return nullptr;
	}

	glfwMakeContextCurrent(handle);
	if(!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
		std::fprintf(stderr, "Failed to initialize GLAD\n");
		glfwDestroyWindow(handle);
		glfwTerminate();
		return nullptr;
	}
	return handle;
}

// X 按钮「只隐藏」语义（setCloseHides(true) / mountChild 的子窗口）：
// 否决默认关闭（不进引擎销毁流程），改为隐藏窗口。原实现是两条同内容的无捕获 lambda，
// 这里提成同一个函数指针，行为完全一致。
void hideOnCloseCallback(GLFWwindow* win) {
	glfwSetWindowShouldClose(win, GLFW_FALSE);
	glfwHideWindow(win);
}

// 字体图集字形范围：框架侧是 16 位码点对（wg2::Glyph），ImGui 的 AddFont* 要 ImWchar*。
// IMGUI_USE_WCHAR32 未启用时两者都是 16 位，可直接按同一布局传递——保持原实现
// 「把 wg2::fontGlyphRanges() 的静态缓冲直接交给 AddFont」的指针生命周期语义。
const ImWchar* nativeGlyphRanges() {
	static_assert(sizeof(ImWchar) == sizeof(wg2::Glyph),
		"ImWchar 与框架 Glyph 宽度不一致（IMGUI_USE_WCHAR32 未启用时二者都是 16 位）");
	return reinterpret_cast<const ImWchar*>(wg2::fontGlyphRanges().data());
}

} // namespace

// ============================================================================
// window::Impl::State —— 全部原生状态（原 window.h 的 class window::Impl 字段 + 实现）
// ============================================================================
// 定义在实现单元里：window.cppm 只留 struct State; 前向声明 + unique_ptr<State>，
// 因此公开模块文件集不需要 GLFW/ImGui 头，使用方也看不到这些成员。
struct window::Impl::State {
	// —— 原生句柄 / 上下文 ——
	GLFWwindow* m_Handle = nullptr;
	ImGuiContext* m_ImGuiContext = nullptr;

	// —— 窗口级内容布局：直接子项登记 / 布局策略 / 四边内边距 / 中央项 ——
	// 每帧由 render() 在 user UI 之后驱动：测量、排列、裁剪并绘制所有直接子项。
	wg2::detail::WindowLayoutEngine m_Layout;

	// —— 注册式每帧机制（引擎在 user UI 之前统一分发）——
	struct Shortcut {
		wg2::Key key = wg2::Key::Unknown;
		bool ctrl = false, shift = false, alt = false;
		std::function<void()> fn;
	};
	std::vector<Shortcut> m_Shortcuts;                    // 快捷键轮询（addShortcut 注册）
	std::vector<std::function<bool()>> m_FileWatchers;    // 文件对话框托管（返回 true = 已写结果，需要新帧）
	std::vector<std::function<void()>> m_FrameFns;        // 应用每帧逻辑（onFrame 注册，user UI 之前分发）
	std::function<void(std::vector<std::string>)> m_DropFn;   // 系统文件拖入（onFilesDropped 注册）

	struct AuxFont { float scale = 1.0f; wg2::FontHandle* out = nullptr; wg2::FontHandle baked{}; };   // 追加字体（装载字体集时写回 baked 与 out）
	std::vector<AuxFont> m_AuxFonts;
	std::vector<std::shared_ptr<window::Impl>> m_Children;   // 挂载的子窗口（mountChild；父关随关，生命周期随父）
	std::function<void()> m_OnClose;                      // 关闭前回调（窗口销毁前调用一次；保存布局等用）

	// —— 运行时字号自适应状态（见 rescale/processAdaptiveScaling）——
	// ImGui 1.92 起字体图集是动态的：按「请求字号」即时栅格化，改 style.FontScaleMain 就能
	// 无级缩放且始终清晰——不重建图集、不拉伸位图、没有"档位"概念（旧版拉伸位图会糊）。
	wg2::Theme m_Theme;                       // 当前已应用主题（字号 = 当前生效字号）
	float m_BaseFontSize = 0.0f;              // 设计字号（构造字号 / 构造时窗口 contentScale）
	float m_ContentScale = 1.0f;              // 当前窗口所在显示器缩放（跨屏时由回调更新）
	float m_RefW = 0.0f, m_RefH = 0.0f;       // 构造时窗口尺寸：尺寸比例基准（该尺寸下比例 = 1.0）
	float m_FontPx = 0.0f;                    // 装入字体用的像素字号（FontScaleMain 的分母基准）
	float m_TargetFontSize = 0.0f;            // 当前生效字号（px）= 基准字号 × FontScaleMain
	float m_PendingScale = 0.0f;              // >0：contentScale 回调置位，帧内安全处理
	float m_PendingRescale = -1.0f;           // >0：显式请求字号（帧内安全时机执行）
	bool m_AutoScaleFont = false;             // 自适应总开关（跨屏 DPI + 尺寸比例）
	wg2::Theme m_PendingTheme;                // 待应用主题（引擎广播 requestTheme 置位）
	bool m_ThemePending = false;
	unsigned long long m_FrameIndex = 0;      // 已渲染帧数（1 起）
	std::function<bool(float)> m_FontLoader;  // 字号 → 装入字体；空 = 默认 CJK 链
	std::vector<wg2::FontSource> m_UiFallbacks;
	std::vector<wg2::FontSource> m_MonoFallbacks;
	bool m_FontCacheDirty = false;            // loader/辅助字体变化：下一帧重装字体集

	bool m_Vsync = true;                      // 垂直同步开关（默认开；setVsync 可运行时切换）
	// 帧率上限（fps；<= 0 表示不限制）：默认 = 主显示器刷新率。
	// vsync 在窗口化合成 / 混合显卡 / 驱动设置下可能不生效（实测 swap 立即返回），
	// 此时没有上限的循环会空转到几千 fps 白烧一个核；引擎在每轮渲染后按此节拍等待。
	float m_FrameLimitFps = 0.0f;
	double frameLimitSeconds() const { return m_FrameLimitFps > 0.0f ? 1.0 / m_FrameLimitFps : 0.0; }
#ifdef _WIN32
	bool m_TimerAcquired = false;             // 本窗口是否持有 1ms 定时器精度
#endif

	// —— 帧调度（事件驱动）：只有「有变化」才产出新帧 ——
	// 立即模式默认每帧全量重建。多窗口下 N 个窗口每轮各做一次全量构建 + 全量 swap，
	// 而 swap 在 vsync 打开时逐个等 vblank（N 个窗口 = N 个 vblank，帧率被除以 N）。
	// 改成按需出帧后：空闲窗口不构建、不提交、不 swap，不再抢 vblank。
	bool m_NeedsRedraw = true;                 // 本窗口需要新帧（首帧必须渲染）
	double m_KeepAliveUntil = 0.0;             // 交互保活到期时刻（悬停动画/工具提示/ImGui 内部计时）
	double m_IdleNext = 0.0;                   // 下一次空闲逻辑 tick 的时刻
	static constexpr double kKeepAliveSeconds = 0.25;   // 交互后持续出帧的时长
	static constexpr double kIdleTickSeconds = 0.08;    // 空闲逻辑 tick（onFrame/文件对话框轮询）间隔

	// —— 帧统计（MKUI_FRAME_STATS=1）：区分「构建耗时」与「等 vsync」 ——
	bool m_StatsOn = false;
	// MKUI_FORCE_REDRAW=1：每帧全量重绘（关掉事件驱动），用于和旧行为做 A/B 基准对比
	bool m_ForceRedraw = false;
	// 连续渲染（关闭事件驱动）：整窗口始终出帧。给"整页都在动"的场景留的逃生口，
	// 默认关；单页/单控件动画优先用 wg2::requestFrame()（动画结束自动停帧）。
	bool m_ContinuousRendering = false;
	static constexpr int kStatWindow = 120;
	int m_StatFrames = 0;                      // 本统计窗口内实际渲染帧数
	int m_StatSkips = 0;                       // 本统计窗口内被整帧跳过的次数
	double m_StatLastRedraw = 0.0;             // 上次渲染时刻（算帧间隔）
	double m_StatIntervalMs = 0.0;             // 累计帧间隔
	double m_StatBuildMs = 0.0;                // 累计构建耗时（NewFrame → Render）
	double m_StatSubmitMs = 0.0;               // 累计提交耗时（RenderDrawData → swap 返回）
	long long m_StatVtx = 0;                   // 累计顶点数
	long long m_StatTextMiss = 0;              // 累计文本度量未命中（真正调用 CalcTextSize）
	long long m_StatCacheHit = 0;              // 累计几何缓存回放次数
	long long m_StatCacheMiss = 0;             // 累计几何缓存重录次数
	std::uint64_t m_LastCacheHit = 0;          // 上次统计时的全局计数（算增量）
	std::uint64_t m_LastCacheMiss = 0;
	std::string m_Title;                       // 窗口标题（统计输出用）

	// ============ 字体：TTF 字节缓存 / 默认 CJK 链 / 等宽字体 ============

	// TTF 字节缓存：重装字体集会重新 Add 字体，而 ImGui 的文件接口每次都重读 18MB 字体文件；
	// 缓存到内存后，重装只付解析/栅格化成本（FontDataOwnedByAtlas=false，指向常驻缓存）。
	static const std::vector<char>* cachedFontFile(const std::filesystem::path& path) {
		static std::unordered_map<std::filesystem::path, std::vector<char>> cache;
		const auto it = cache.find(path);
		if(it != cache.end()) return &it->second;
		std::ifstream f(path, std::ios::binary | std::ios::ate);
		if (!f) return nullptr;
		const std::streamoff size = f.tellg();
		if (size <= 0 || size > std::numeric_limits<int>::max()) return nullptr;
		std::vector<char> data(static_cast<std::size_t>(size));
		f.seekg(0, std::ios::beg);
		if (!f.read(data.data(), size)) return nullptr;
		return &cache.emplace(path, std::move(data)).first->second;
	}
	static ImFont* addFontFromFile(const std::filesystem::path& path, float px,
		const ImFontConfig* cfg, const ImWchar* ranges) {
		if(const std::vector<char>* bytes = cachedFontFile(path)) {
			ImFontConfig local = cfg ? *cfg : ImFontConfig{};
			local.FontDataOwnedByAtlas = false;
			return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
				const_cast<char*>(bytes->data()), static_cast<int>(bytes->size()), px, &local, ranges);
		}
		return nullptr;
	}

	static void mergeFontFallbacks(ImFont* target, const std::vector<wg2::FontSource>& sources) {
		ImFontConfig config;
		config.MergeMode = true;
		config.DstFont = target;
		config.OversampleH = config.OversampleV = 1;
		config.PixelSnapH = true;
		for (const auto& source : sources) {
			if (source.faceIndex > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) continue;
			config.FontNo = source.faceIndex;
			// 0 继承目标字体的基准字号，由动态图集按需加载字形。
			addFontFromFile(source.path, 0.0f, &config, nullptr);
		}
	}

	// 默认字体链：按字号加载中文（雅黑→黑体→宋体）。
	// 字形 = 「常用汉字」+ 应用登记用字（setExtraGlyphs）：重建快且覆盖界面文案；
	// 需要全量 CJK（生僻字）时设 MKUI_FONT_FULL_CJK=1。
	// ImGui 默认字体仅含 ASCII，中文会渲染成“?”；全部缺失时退回默认字体
	static bool defaultFontLoader(float fontSize) {
		static const char* cjkFonts[] = {
			"C:\\Windows\\Fonts\\msyh.ttc",   // 微软雅黑
			"C:\\Windows\\Fonts\\simhei.ttf", // 黑体
			"C:\\Windows\\Fonts\\simsun.ttc", // 宋体
		};
		// 1x 采样：1.92 动态图集按请求字号即时栅格化，采样倍数直接决定每个字号的栅格化开销
		ImFontConfig cfg;
		cfg.OversampleH = 1;
		cfg.OversampleV = 1;
		cfg.PixelSnapH = true;
		const ImWchar* ranges = nativeGlyphRanges();
		for(const char* path : cjkFonts) {
			if(addFontFromFile(path, fontSize, &cfg, ranges)) {
				return true;
			}
		}
		return false;
	}

	// 追加字体（等宽编程字体）：优先系统常见编程字体，找不到则退回内置点阵字体。
	// 再合并「常用汉字」子集——Consolas 之类没有 CJK，代码里写中文注释时不会出现 '?'。
	wg2::FontHandle loadMonoFont(float px) {
		ImGuiIO& io = ImGui::GetIO();
		static const char* kMonoFonts[] = {
			"C:\\Windows\\Fonts\\consola.ttf",   // Consolas（VS / Windows 终端默认）
			"C:\\Windows\\Fonts\\CascadiaMono.ttf",
			"C:\\Windows\\Fonts\\CascadiaCode.ttf",
			"C:\\Windows\\Fonts\\lucon.ttf",     // Lucida Console
			"C:\\Windows\\Fonts\\cour.ttf",      // Courier New
		};
		auto exists = [](const char* path) {
			std::ifstream f(path, std::ios::binary);
			return static_cast<bool>(f);
		};
		ImFont* mono = nullptr;
		for(const char* path : kMonoFonts) {
			if(!exists(path)) continue;
			mono = addFontFromFile(path, px, nullptr, nullptr);
			if(mono) break;
		}
		if(!mono) {   // 兜底：内置点阵字体
			ImFontConfig cfg;
			cfg.SizePixels = px;
			mono = io.Fonts->AddFontDefault(&cfg);
		}
		static const char* kCjkFonts[] = {
			"C:\\Windows\\Fonts\\msyh.ttc",
			"C:\\Windows\\Fonts\\simhei.ttf",
		};
		for(const char* path : kCjkFonts) {
			if(!exists(path)) continue;
			ImFontConfig merge;
			merge.MergeMode = true;
			if(addFontFromFile(path, px, &merge, nativeGlyphRanges())) break;
		}
		if (mono) mergeFontFallbacks(mono, m_MonoFallbacks);
		return wg2::FontHandle{static_cast<void*>(mono)};
	}

	// ============ 请求（延迟到帧边界执行）============

	// 请求显式字号：任意时机可调（含 UI 回调内），实际执行延迟到下一帧
	// render 顶部（NewFrame 之前）——字体重装配与样式改写在帧边界才安全
	void requestRescale(float fontSize) {
		if(fontSize <= 0.0f) return;
		m_PendingRescale = fontSize;
		wake();   // 字号变更在下一帧顶部执行：必须保证有下一帧
	}

	// 请求换肤（引擎 applyThemeAll 广播用）：延迟到本窗口自己帧内应用，
	// 避免在别的窗口帧内切换本窗口上下文（跨窗口安全）
	void requestTheme(const wg2::Theme& t) {
		m_PendingTheme = t;
		m_ThemePending = true;
		wake();   // 换肤在下一帧顶部应用：必须保证有下一帧
	}

	// ============ 字号自适应 ============

	// 当前窗口尺寸比例：构造尺寸 = 1.0，夹在 0.70~1.60（宽而矮的窗口取较小者，不会放大到溢出）
	float sizeRatio(int w, int h) const {
		const float ratioW = m_RefW > 0.0f ? static_cast<float>(w) / m_RefW : 1.0f;
		const float ratioH = m_RefH > 0.0f ? static_cast<float>(h) / m_RefH : 1.0f;
		return std::clamp(std::min(ratioW, ratioH), 0.70f, 1.60f);
	}

	// —— 字体装入（ImGui 1.92 动态图集）——
	// 1.92 起字体图集按「请求字号」即时栅格化（ImFontBaked 池，带回收），
	// 所以整个窗口生命周期只需装入一次字体：字号变化只改 style.FontScaleMain。
	// 换装入链 / 增删辅助字体属于一次性装配动作，走 loadFontSet 重装。
	void loadFontSet(float px) {
		if(px <= 0.0f) return;
		ImGuiIO& io = ImGui::GetIO();
		// 只清字体、不动纹理：上游建议换字体用 ClearFonts()（Clear() 会丢弃纹理更新队列）
		io.Fonts->ClearFonts();
		wg2::detail::bumpFontGeneration();    // ImFont 地址会复用：跨帧文本度量缓存作废
		wg2::detail::bumpCacheGeneration();   // 已录制几何（字体 UV/字宽）作废
		m_FontPx = px;
		if(m_FontLoader) m_FontLoader(px);
		else defaultFontLoader(px);
		ImFontConfig defaultConfig;
		defaultConfig.SizePixels = px;
		ImFont* main = io.Fonts->Fonts.empty() ? io.Fonts->AddFontDefault(&defaultConfig) : io.Fonts->Fonts[0];
		if (main) mergeFontFallbacks(main, m_UiFallbacks);
		io.FontDefault = main;
		for(auto& aux : m_AuxFonts) {
			aux.baked = loadMonoFont(px * aux.scale);
			if(aux.out) *aux.out = aux.baked;
		}
		// 基准字号 = 装入字号；之后的缩放全部走 FontScaleMain（按需栅格化 → 不糊）
		ImGui::GetStyle().FontSizeBase = m_FontPx;
		m_FontCacheDirty = false;
	}

	// 应用生效字号：只改样式缩放系数，不动图集。
	// ImGui 按 round(FontSizeBase × FontScaleMain) 即时栅格化字形 → 任意比例都清晰。
	void applyFontSize(float target) {
		if(target <= 0.0f || m_FontPx <= 0.0f) return;
		if(std::fabs(target - m_TargetFontSize) < 0.01f) return;
		m_TargetFontSize = target;
		ImGuiStyle& style = ImGui::GetStyle();
		style.FontSizeBase = m_FontPx;
		style.FontScaleMain = target / m_FontPx;
		m_Theme.fontSize = target;   // 几何（内边距/间距/圆角）随生效字号联动
		wg2::detail::applyThemeToContext(m_ImGuiContext, m_Theme);   // 内部推进几何缓存代数
	}

	// 帧内自适应处理（render 顶部，上下文/GL 已切到本窗口，NewFrame 之前）：
	//   A 显式请求（rescale/setFontLoader/addAuxFont）：重设设计字号基线 / 重装字体集
	//   B 跨屏/系统 DPI：窗口尺寸按比例同步 + 字号重算（动态图集按新密度栅格化，无需重建）
	//   C 尺寸比例：比例 = min(宽/构造宽, 高/构造高)——取小者，宽而矮的窗口不会把字号放大到溢出；
	//      目标字号 = 设计字号 × 比例 × contentScale
	void processAdaptiveScaling() {
		if (m_FontCacheDirty) loadFontSet(m_FontPx);
		if(m_PendingRescale > 0.0f) {
			const float px = m_PendingRescale;
			m_PendingRescale = -1.0f;
			int w = 0, h = 0;
			glfwGetWindowSize(m_Handle, &w, &h);
			const float denom = m_ContentScale * sizeRatio(w, h);
			if(denom > 0.0f) m_BaseFontSize = px / denom;   // 显式字号 = 新的设计基线
			applyFontSize(px);
		}
		if(m_PendingScale > 0.0f) {
			const float k = m_PendingScale / m_ContentScale;
			m_ContentScale = m_PendingScale;
			m_PendingScale = 0.0f;
			int w = 0, h = 0;
			glfwGetWindowSize(m_Handle, &w, &h);
			glfwSetWindowSize(m_Handle, static_cast<int>(w * k), static_cast<int>(h * k));
		}
		if(!m_AutoScaleFont) return;

		int w = 0, h = 0;
		glfwGetWindowSize(m_Handle, &w, &h);
		applyFontSize(m_BaseFontSize * sizeRatio(w, h) * m_ContentScale);
	}

	// ============ 帧调度 ============

	// 唤醒：本窗口需要产出新帧（输入事件 / 状态变化 / 应用主动 requestFrame）。
	// 同时开一个短保活窗口：悬停动画、延迟工具提示、ImGui 内部计时都需要"事件之后再画几帧"。
	void wake() {
		m_NeedsRedraw = true;
		m_KeepAliveUntil = glfwGetTime() + kKeepAliveSeconds;
	}
	// 空闲期是否还有必须跑的每帧逻辑（onFrame / 文件对话框轮询）。
	// 没有的话完全不推进 ImGui 帧 —— 关键：空闲 tick 若只提交主窗口、不提交
	// BeginChild 子窗口，会让子窗口 WasActive 变 false，下一帧 FindHoveredWindowEx
	// 直接跳过它 → 导航栏等子窗口内的控件点击/悬停全部失效。
	bool hasIdleWork() const { return !m_FrameFns.empty() || !m_FileWatchers.empty(); }

	// 本窗口当前是否需要新帧：显式请求，或处于交互保活窗口内
	bool needsFrame() const {
		if(m_ForceRedraw || m_ContinuousRendering) return true;   // 连续渲染 / 基准对比
		return m_NeedsRedraw || (m_KeepAliveUntil > 0.0 && glfwGetTime() < m_KeepAliveUntil);
	}

	// 帧统计：每 kStatWindow 帧打印一行（仅 MKUI_FRAME_STATS=1 时输出）
	void accumulateStats(double buildMs, double submitMs, long long vtx) {
		const double now = glfwGetTime();
		if(m_StatLastRedraw > 0.0) m_StatIntervalMs += (now - m_StatLastRedraw) * 1000.0;
		m_StatLastRedraw = now;
		m_StatBuildMs += buildMs;
		m_StatSubmitMs += submitMs;
		m_StatVtx += vtx;
		m_StatTextMiss += static_cast<long long>(wg2::detail::takeTextMeasureMisses());
		{
			const std::uint64_t hit = wg2::detail::cacheHits();
			const std::uint64_t miss = wg2::detail::cacheMisses();
			m_StatCacheHit += static_cast<long long>(hit - m_LastCacheHit);
			m_StatCacheMiss += static_cast<long long>(miss - m_LastCacheMiss);
			m_LastCacheHit = hit;
			m_LastCacheMiss = miss;
		}
		++m_StatFrames;
		if(m_StatFrames < kStatWindow) return;
		if(m_StatsOn) {
			const double n = static_cast<double>(m_StatFrames);
			std::printf("[mkui][%s] frames=%d skipped=%d interval=%.2fms build=%.2fms submit=%.2fms vtx=%.0f textmiss=%.1f geom=%.1f/%.1f limit=%.0ffps\n",
				m_Title.c_str(), m_StatFrames, m_StatSkips,
				m_StatIntervalMs / n, m_StatBuildMs / n, m_StatSubmitMs / n,
				static_cast<double>(m_StatVtx) / n,
				static_cast<double>(m_StatTextMiss) / n,
				static_cast<double>(m_StatCacheHit) / n, static_cast<double>(m_StatCacheMiss) / n,
				static_cast<double>(m_FrameLimitFps));
			std::fflush(stdout);
		}
		m_StatFrames = 0;
		m_StatSkips = 0;
		m_StatIntervalMs = 0.0;
		m_StatBuildMs = 0.0;
		m_StatSubmitMs = 0.0;
		m_StatVtx = 0;
		m_StatTextMiss = 0;
		m_StatCacheHit = 0;
		m_StatCacheMiss = 0;
	}

	// ============ 建窗（window 构造调用）============
	// GLFW/GLAD/渲染后端初始化失败时保持无效状态（m_Handle == nullptr），
	// 由调用方用 window::valid() 判断并安全早退。
	void create(std::string_view title, int width, int height) {
		m_Title = std::string(title);
		m_StatsOn = std::getenv("MKUI_FRAME_STATS") != nullptr;   // 帧统计：确认瓶颈在构建还是等 vsync
		m_ForceRedraw = std::getenv("MKUI_FORCE_REDRAW") != nullptr;   // 基准对比：每帧全量重绘
		// 帧率上限默认 = 主显示器刷新率（取不到时 60）：保证活跃时也不会空转到几千 fps
		m_FrameLimitFps = 60.0f;
		if(GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
			if(const GLFWvidmode* vm = glfwGetVideoMode(mon)) {
				if(vm->refreshRate > 0) m_FrameLimitFps = static_cast<float>(vm->refreshRate);
			}
		}
		if(const char* env = std::getenv("MKUI_FRAME_LIMIT")) {   // 压测/对比：覆盖帧率上限
			const float fps = static_cast<float>(std::atof(env));
			if(fps > 0.0f) m_FrameLimitFps = fps;
		}

		m_Handle = initOpenGLWindow(m_Title.c_str(), width, height);
		// 建窗失败：保持空句柄，跳过全部 GLFW/ImGui 初始化（不注册进引擎）
		if(!m_Handle) return;
		glfwSetWindowUserPointer(m_Handle, this);
		glfwMakeContextCurrent(m_Handle);

		IMGUI_CHECKVERSION();
		m_ImGuiContext = ImGui::CreateContext();
		ImGui::SetCurrentContext(m_ImGuiContext);

		// 键盘导航（Tab/方向键/回车）与平台 IME 候选框定位
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
#ifdef MK_HAS_GLFW_NATIVE
		ImGui::GetPlatformIO().Platform_SetImeDataFn = &State::SetImeData;
#endif

		// 全局默认主题（setDefaultTheme 须在首个窗口创建前调用；此处读取默认值）
		m_Theme = wg2::defaultTheme();
		const wg2::Theme& theme = m_Theme;

		// 自适应状态初始化（先算 contentScale：设计字号由它归一）：
		//   设计字号 = 构造字号 / 本窗口所在显示器的 contentScale（剥离 scaledForMonitor 预乘）
		//   比例基准 = 构造时的窗口尺寸（此后按尺寸比例无级缩放，构造尺寸下比例恒为 1.0）
		{
			int w0 = 0, h0 = 0;
			glfwGetWindowSize(m_Handle, &w0, &h0);
			m_RefW = w0 > 0 ? static_cast<float>(w0) : 1.0f;
			m_RefH = h0 > 0 ? static_cast<float>(h0) : 1.0f;
			float sx = 0.0f, sy = 0.0f;
			glfwGetWindowContentScale(m_Handle, &sx, &sy);
			m_ContentScale = (sx > 0.0f && sy > 0.0f) ? (sx + sy) * 0.5f : wg2::dpiScale();
		}
		// 按主题字号装入默认字体链（中文常用字形，见 defaultFontLoader）。
		// 1.92 动态图集按需栅格化：整个生命周期只装这一次，之后字号变化只改 FontScaleMain。
		loadFontSet(theme.fontSize);
		m_BaseFontSize = theme.fontSize / m_ContentScale;
		m_TargetFontSize = theme.fontSize;

		// 应用默认主题（几何随 fontSize 等比），可用 setTheme 换肤
		wg2::detail::applyThemeToContext(m_ImGuiContext, theme);

		// 帧率上限依赖毫秒级等待：窗口存活期间提高定时器精度（全部关闭后恢复）
#ifdef _WIN32
		TimerResolution::acquire();
		m_TimerAcquired = true;
#endif

		// 初始化 ImGui 的 OpenGL3 后端
		ImGui_ImplGlfw_InitForOpenGL(m_Handle, true);
		ImGui_ImplOpenGL3_Init("#version 130");

		// 默认开启垂直同步（防撕裂、限制渲染帧率）；可 setVsync 运行时切换
		glfwSwapInterval(m_Vsync ? 1 : 0);

		glfwSetMouseButtonCallback(m_Handle, State::MouseButtonCallback);
		glfwSetScrollCallback(m_Handle, State::ScrollCallback);
		glfwSetKeyCallback(m_Handle, State::KeyCallback);
		glfwSetCharCallback(m_Handle, State::CharCallback);
		glfwSetCursorPosCallback(m_Handle, State::CursorPosCallback);
		glfwSetDropCallback(m_Handle, State::DropCallback);
		glfwSetWindowContentScaleCallback(m_Handle, State::ContentScaleCallback);
		// 事件驱动渲染的唤醒源：焦点 / 光标进入 / 尺寸变化 / 系统要求重绘
		glfwSetWindowFocusCallback(m_Handle, State::FocusCallback);
		glfwSetCursorEnterCallback(m_Handle, State::CursorEnterCallback);
		glfwSetFramebufferSizeCallback(m_Handle, State::FramebufferSizeCallback);
		glfwSetWindowRefreshCallback(m_Handle, State::WindowRefreshCallback);
		glfwSetWindowIconifyCallback(m_Handle, State::IconifyCallback);
		glfwSetWindowMaximizeCallback(m_Handle, State::MaximizeCallback);
	}

	// ============ 关闭 ============

	// 真正关闭窗口：销毁 GLFW 窗口并清理 ImGui 后端/上下文。
	// 与 shared_ptr 引用计数无关——引擎发现窗口关闭、或调用方主动 close()，
	// 都会立即销毁窗口状态，所有共享句柄同步失效（nativeWindowHandle() 返回 0）。
	void close() {
		if(!m_Handle) return;

		// 关闭前回调：此时 GLFW 句柄仍有效（glfwGetWindowPos/Size 可用），调用方在此保存布局
		if(m_OnClose) { auto fn = std::move(m_OnClose); m_OnClose = nullptr; fn(); }

		glfwMakeContextCurrent(m_Handle);
		if(m_ImGuiContext) {
			ImGui::SetCurrentContext(m_ImGuiContext);

			// 窗口级资源回收：默认纹理（GL 对象，需当前 GL 上下文）与
			// 等宽字体 provider（可能捕获了本窗口/主窗口对象，销毁上下文前按 context 清掉）
			wg2::releaseDefaultTexture(m_ImGuiContext);
			wg2::clearMonoFontProvider(m_ImGuiContext);

			// 清理顺序很关键：ImGui 的 GLFW 后端在 Windows 上把 WndProc 钩子装到每个窗口上，
			// 钩子会读取“当前上下文”的后端数据（GetBackendData），且对空指针无保护。
			// glfwDestroyWindow 期间系统会向仍存活的窗口同步发送激活等消息，
			// 因此 GLFW 后端必须存活到 DestroyWindow 之后，否则钩子拿到已释放的 bd → 空指针崩溃。
			ImGui_ImplOpenGL3_Shutdown();              // 1. 渲染后端（需要当前 GL 上下文）
			ImGui_ImplGlfw_RestoreCallbacks(m_Handle); // 2. 窗口尚存活时恢复 GLFW 回调，避免 Shutdown 访问已销毁窗口
			glfwMakeContextCurrent(nullptr);           // 3. 解除当前 GL 上下文，再销毁窗口
			glfwDestroyWindow(m_Handle);               // 4. 销毁窗口（此期间后端数据仍有效，钩子安全）
			m_Handle = nullptr;
			ImGui_ImplGlfw_Shutdown();                 // 5. 平台后端收尾（窗口已销毁，钩子清理失败无害）
			ImGui::DestroyContext(m_ImGuiContext);
			m_ImGuiContext = nullptr;
		}
		else {
			glfwDestroyWindow(m_Handle);
			m_Handle = nullptr;
		}
#ifdef _WIN32
		if(m_TimerAcquired) {
			TimerResolution::release();
			m_TimerAcquired = false;
		}
#endif
	}

	// ============ 渲染一帧 ============

	void render() {
		if(!m_Handle) return;
		// 隐藏/最小化窗口不空转：无新帧可产生（引擎据此在全部无帧时等待事件）
		if(!visible() || minimized()) return;

		// —— 帧调度：不需要新帧就整帧跳过（不提交、不 swap）——
		// 没有任何每帧逻辑（onFrame / 文件对话框轮询）时：完全休眠，连 ImGui 帧都不推进。
		// 有每帧逻辑时：按 kIdleTickSeconds 跑一次「逻辑 tick」——完整重建 UI（必须！
		// ImGui 的悬停/点击依赖上一帧提交过该窗口 WasActive，只跑回调不建 UI 会让
		// BeginChild 子窗口失活、点击丢失），但不提交 GPU、不 swap（不抢 vblank）。
		const bool redraw = needsFrame();
		if(!redraw) {
			// 没有任何每帧逻辑 → 完全休眠：不推进 ImGui 帧（保住窗口活跃状态，悬停/点击才不会失效）
			if(!hasIdleWork()) { ++m_StatSkips; return; }
			const double now = glfwGetTime();
			if(now < m_IdleNext) { ++m_StatSkips; return; }
			m_IdleNext = now + kIdleTickSeconds;
		}
		m_NeedsRedraw = false;
		wg2::consumeFrameRequests();   // 清掉上一帧遗留的续帧请求

		glfwMakeContextCurrent(m_Handle);
		ImGui::SetCurrentContext(m_ImGuiContext);

		// 最小化守卫：帧缓冲 0 尺寸时跳过整帧（0 尺寸布局会破坏 ImGui 窗口/ID 栈）
		int fbw0 = 0, fbh0 = 0;
		glfwGetFramebufferSize(m_Handle, &fbw0, &fbh0);
		if(fbw0 <= 0 || fbh0 <= 0) {
			if(redraw) m_NeedsRedraw = true;   // 尺寸暂不可用：下一轮再试
			return;
		}
		processAdaptiveScaling();   // A/B/C 字号自适应（样式改动须在 NewFrame 前）
		if(m_ThemePending) {   // 引擎广播的延迟换肤：本帧上下文即本窗口，安全应用
			m_Theme = m_PendingTheme;
			m_Theme.fontSize = m_TargetFontSize;
			wg2::detail::applyThemeToContext(m_ImGuiContext, m_Theme);
			m_ThemePending = false;
		}

		int display_w = 0, display_h = 0;
		glfwGetFramebufferSize(m_Handle, &display_w, &display_h);
		if(redraw) {
			glViewport(0, 0, display_w > 0 ? display_w : 1, display_h > 0 ? display_h : 1);
			glClearColor(0.11f, 0.11f, 0.11f, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT);
			++m_FrameIndex;
		}

		const auto tBuild0 = std::chrono::steady_clock::now();
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		ImGuiViewport* viewport = ImGui::GetMainViewport();

		ImGui::SetNextWindowPos(viewport->Pos);
		ImGui::SetNextWindowSize(viewport->Size);

		ImGuiWindowFlags window_flags =
			ImGuiWindowFlags_NoTitleBar |        // 无标题栏
			ImGuiWindowFlags_NoResize |          // 不可改变大小
			ImGuiWindowFlags_NoMove |            // 不可移动
			ImGuiWindowFlags_NoCollapse |        // 不可折叠
			ImGuiWindowFlags_NoBringToFrontOnFocus |
			ImGuiWindowFlags_NoScrollbar |         // 全屏画布：自适应布局恒等于窗口尺寸，禁滚动
			ImGuiWindowFlags_NoScrollWithMouse |
			ImGuiWindowFlags_NoNavFocus;

		ImGui::Begin("MainFullWindow", nullptr, window_flags);
		// 注册式机制分发（user UI 之前，状态变更当帧可见）：① 应用每帧逻辑 ② 快捷键 ③ 文件对话框 poll
		for(std::size_t i = 0, n = m_FrameFns.size(); i < n; ++i) m_FrameFns[i]();
		{
			ImGuiIO& io = ImGui::GetIO();
			for(const auto& sc : m_Shortcuts) {
				if(sc.ctrl == io.KeyCtrl && sc.shift == io.KeyShift && sc.alt == io.KeyAlt
				   && ImGui::IsKeyPressed(static_cast<ImGuiKey>(wg2::backend::KeyNativeCode(sc.key)), false)) sc.fn();
			}
		}
		for(const auto& watch : m_FileWatchers) { if(watch()) wake(); }

		// 窗口级布局由窗口自动驱动（直接子项与窗口交互；应用侧零布局调用）
		// 坐标约定：传给子项的 Rect 是窗口局部坐标（与 contentRect() 一致；内边距已扣除）
		// 空闲逻辑 tick 也重建：ImGui 的悬停/点击依赖「上一帧提交过该窗口」
		// （WasActive），只跑 onFrame 不建 UI 会让 BeginChild 子窗口失活，导致点击丢失。
		{
			const ImVec2 p = ImGui::GetCursorPos();
			const ImVec2 avail = ImGui::GetContentRegionAvail();
			m_Layout.draw(wg2::Rect{p.x, p.y, std::max(0.0f, avail.x), std::max(0.0f, avail.y)});
		}
		ImGui::End();

		// 诊断：处理鼠标点击的那一帧，打印本帧真实 hover 状态（MKUI_FRAME_STATS=1）
		if(m_StatsOn && redraw) {
			ImGuiIO& dio = ImGui::GetIO();
			if(dio.MouseClicked[0] || dio.MouseReleased[0]) {
				std::printf("[mkui][%s] click-frame pos=%.0f,%.0f down=%d clicked=%d released=%d anyHovered=%d captureMouse=%d\n",
					m_Title.c_str(), dio.MousePos.x, dio.MousePos.y,
					dio.MouseDown[0] ? 1 : 0, dio.MouseClicked[0] ? 1 : 0,
					dio.MouseReleased[0] ? 1 : 0, ImGui::IsAnyItemHovered() ? 1 : 0,
					dio.WantCaptureMouse ? 1 : 0);
				std::fflush(stdout);
			}
		}

		ImGui::Render();
		const double buildMs = elapsedMs(tBuild0);
		if(!redraw) {
			// 逻辑 tick：不提交、不 swap；但控件在 draw 里请求的续帧照样生效
			(void)wg2::detail::takeTextMeasureMisses();   // tick 的度量不计入帧统计
			if(wg2::consumeFrameRequests() > 0) m_NeedsRedraw = true;
			return;
		}

		const auto tSubmit0 = std::chrono::steady_clock::now();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(m_Handle);   // 等 vsync —— 多窗口串行化的来源
		const double submitMs = elapsedMs(tSubmit0);

		// 动画自续帧：控件在 draw 里 requestFrame() → 下一帧继续渲染
		if(wg2::consumeFrameRequests() > 0) m_NeedsRedraw = true;

		const ImDrawData* dd = ImGui::GetDrawData();
		accumulateStats(buildMs, submitMs, dd ? static_cast<long long>(dd->TotalVtxCount) : 0);
	}

	// 无句柄（已关闭）或收到关闭请求都视为应移出引擎
	bool shouldClose() const {
		return !m_Handle || glfwWindowShouldClose(m_Handle);
	}

	// 窗口可见性 / 最小化状态（GLFW 属性）：引擎据此判断本轮是否有新帧可产生
	bool visible() const {
		return m_Handle != nullptr && glfwGetWindowAttrib(m_Handle, GLFW_VISIBLE) != 0;
	}
	bool minimized() const {
		return m_Handle != nullptr && glfwGetWindowAttrib(m_Handle, GLFW_ICONIFIED) != 0;
	}

	// ============ GLFW 回调（全部静态：user pointer 指向本 State）============

	static void MouseButtonCallback(GLFWwindow* win, int button, int action, int mods) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();   // 按下/松开改变悬停与激活状态：需要新帧
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_MouseButtonCallback(win, button, action, mods);
		if(impl->m_StatsOn) {
			std::printf("[mkui][%s] mouse button=%d action=%d pos=%.0f,%.0f\n",
				impl->m_Title.c_str(), button, action,
				ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y);
			std::fflush(stdout);
		}
	}
	static void ScrollCallback(GLFWwindow* win, double xoffset, double yoffset) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_ScrollCallback(win, xoffset, yoffset);
	}
	static void KeyCallback(GLFWwindow* win, int key, int scancode, int action, int mods) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_KeyCallback(win, key, scancode, action, mods);
	}
	static void CharCallback(GLFWwindow* win, unsigned int c) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_CharCallback(win, c);
	}
	static void CursorPosCallback(GLFWwindow* win, double x, double y) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();   // 鼠标移动改变悬停项：需要新帧
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_CursorPosCallback(win, x, y);
	}
	// 焦点变化：键盘导航/悬停高亮状态变化 → 需要新帧；转发给后端（io.AddFocusEvent）
	static void FocusCallback(GLFWwindow* win, int focused) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_WindowFocusCallback(win, focused);
	}
	// 光标进入/离开：悬停状态复位 → 需要新帧
	static void CursorEnterCallback(GLFWwindow* win, int entered) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl || !impl->m_ImGuiContext) return;
		impl->wake();
		CurrentContextGuard contextGuard(impl->m_ImGuiContext);
		ImGui_ImplGlfw_CursorEnterCallback(win, entered);
	}
	// 帧缓冲尺寸变化（拖拽缩放/跨屏 DPI）：必须出新帧，否则画面尺寸停在旧帧
	static void FramebufferSizeCallback(GLFWwindow* win, int, int) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
	}
	// 系统要求重绘（窗口被遮挡后露出）：必须出新帧，否则显示陈旧内容
	static void WindowRefreshCallback(GLFWwindow* win) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
	}
	// 最小化 / 最大化 / 还原：窗口内容需要重绘（还原时没有输入事件，必须靠这里唤醒）
	static void IconifyCallback(GLFWwindow* win, int) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
	}
	static void MaximizeCallback(GLFWwindow* win, int) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
	}
	// 跨屏拖动/系统缩放变化：只记录新比例（回调线程/时机不安全，
	// 不碰 GL 与 ImGui），下一帧 render 顶部统一处理
	static void ContentScaleCallback(GLFWwindow* win, float xscale, float) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
		if(!impl->m_AutoScaleFont || xscale <= 0.0f) return;
		impl->m_PendingScale = xscale;
	}
	// 系统文件拖入：转交应用回调（路径列表）
	static void DropCallback(GLFWwindow* win, int count, const char** paths) {
		auto impl = static_cast<State*>(glfwGetWindowUserPointer(win));
		if(!impl) return;
		impl->wake();
		if(!impl->m_DropFn) return;
		std::vector<std::string> files;
		files.reserve(static_cast<std::size_t>(count > 0 ? count : 0));
		for(int i = 0; i < count; ++i) {
			if(paths && paths[i]) files.emplace_back(paths[i]);
		}
		if(!files.empty()) impl->m_DropFn(std::move(files));
	}
#ifdef MK_HAS_GLFW_NATIVE
	// 输入法候选框跟随输入位置（ImGui 平台 IME 回调）
	static void SetImeData(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData* data) {
		if(!data || !data->WantVisible) return;
		GLFWwindow* glfwWin = glfwGetCurrentContext();
		if(!glfwWin) return;
		HWND hwnd = glfwGetWin32Window(glfwWin);
		if(!hwnd) return;
		HIMC himc = ImmGetContext(hwnd);
		if(!himc) return;
		COMPOSITIONFORM cf{};
		cf.dwStyle = CFS_POINT;
		cf.ptCurrentPos.x = static_cast<LONG>(data->InputPos.x);
		cf.ptCurrentPos.y = static_cast<LONG>(data->InputPos.y + data->InputLineHeight);
		ImmSetCompositionWindow(himc, &cf);
		CANDIDATEFORM cand{};
		cand.dwIndex = 0;
		cand.dwStyle = CFS_CANDIDATEPOS;
		cand.ptCurrentPos = cf.ptCurrentPos;
		ImmSetCandidateWindow(himc, &cand);
		ImmReleaseContext(hwnd, himc);
	}
#endif
};

// ============================================================================
// window::Impl —— 构造/析构 + 建窗
// ============================================================================

window::Impl::Impl() : m_State(std::make_unique<State>()) {}
window::Impl::~Impl() {
	if(m_State) close();   // 原 window.h：Impl 析构时再次 close()（已关闭则为空操作）
}

void window::Impl::create(std::string_view title, int width, int height) {
	m_State->create(title, width, height);
}

// ============================================================================
// window::Impl —— 引擎（mkui<WindowT>）需要的窄操作
// ============================================================================

void window::Impl::render() { m_State->render(); }

bool window::Impl::shouldClose() const { return m_State->shouldClose(); }

void window::Impl::close() {
	// 子窗口跟随关闭：置 shouldClose 后由引擎循环在各自迭代执行有序清理
	//（不在本窗口 close 内嵌套销毁，保持各自上下文独立的关闭顺序）
	for(auto& c : m_State->m_Children) {
		if(c && c->m_State->m_Handle) glfwSetWindowShouldClose(c->m_State->m_Handle, true);
	}
	m_State->close();
}

bool window::Impl::visible() const { return m_State->visible(); }
bool window::Impl::minimized() const { return m_State->minimized(); }
bool window::Impl::needsFrame() const { return m_State->needsFrame(); }
double window::Impl::frameLimitSeconds() const { return m_State->frameLimitSeconds(); }

float window::Impl::fontSize() const {
	// 原 window::fontSize：已关闭（无原生句柄）时返回 0
	return m_State->m_Handle ? m_State->m_TargetFontSize : 0.0f;
}

void window::Impl::requestTheme(const wg2::Theme& theme) { m_State->requestTheme(theme); }
void window::Impl::requestRescale(float fontSize) { m_State->requestRescale(fontSize); }

void window::Impl::activateContext() {
	// 引擎在 PollEvents 前后兜底切上下文；无上下文时无操作
	if(m_State->m_ImGuiContext) ImGui::SetCurrentContext(m_State->m_ImGuiContext);
}

Mk::wg2::NativeContextHandle window::Impl::context() const {
	return m_State->m_ImGuiContext;
}

// ============================================================================
// window::Impl —— window 成员函数使用的窄操作
// ============================================================================

bool window::Impl::valid() const { return m_State->m_Handle != nullptr; }

std::uintptr_t window::Impl::nativeWindowHandle() const {
	// 原生窗口句柄（HWND）只作诊断/打印；关闭后为 0
#ifdef MK_HAS_GLFW_NATIVE
	if(m_State->m_Handle) return reinterpret_cast<std::uintptr_t>(glfwGetWin32Window(m_State->m_Handle));
	return 0;
#else
	return reinterpret_cast<std::uintptr_t>(m_State->m_Handle);
#endif
}

unsigned long long window::Impl::frameIndex() const { return m_State->m_FrameIndex; }

// ============ 窗口级内容布局：直接子项管理（Mk::wg2::detail::WindowLayoutEngine） ============

void window::Impl::addLayoutItem(const wg2::BorrowedWidget& widget, const wg2::Placement& placement,
	bool explicitPlacement) {
	m_State->m_Layout.addWidget(widget, placement, explicitPlacement);
	wake();
}

void window::Impl::setLayoutPlacement(const void* object, const wg2::Placement& placement,
	bool explicitPlacement) {
	m_State->m_Layout.setPlacement(object, placement, explicitPlacement);
	wake();
}

bool window::Impl::removeLayoutItem(const void* object) {
	const bool removed = m_State->m_Layout.removeWidget(object);
	if (removed) wake();
	return removed;
}

void window::Impl::setCentralLayoutItem(const wg2::BorrowedWidget& widget, int padMode, float padX, float padY) {
	switch (padMode) {
	case 2: m_State->m_Layout.setCentralWidget(widget, padX, padY); break;
	case 1: m_State->m_Layout.setCentralWidget(widget, padX); break;
	default: m_State->m_Layout.setCentralWidget(widget); break;
	}
	wake();
}

void window::Impl::setColumnLayout(float spacing) {
	m_State->m_Layout.setColumnLayout(spacing);
	wake();
}
void window::Impl::setRowLayout(float spacing) {
	m_State->m_Layout.setRowLayout(spacing);
	wake();
}
void window::Impl::setOverlayLayout() {
	m_State->m_Layout.setOverlayLayout();
	wake();
}
void window::Impl::setAnchorLayout() {
	m_State->m_Layout.setAnchorLayout();
	wake();
}
void window::Impl::setLayoutPadding(const wg2::Insets& insets) {
	m_State->m_Layout.setPadding(insets);
	wake();
}

// 当前帧内容区（窗口局部坐标；内边距已扣除，由本次布局决定；须在帧内调用）
wg2::Rect window::Impl::contentRect() const {
	return m_State->m_Layout.contentRect();
}

// 切换本窗口主题（每窗口独立 ImGui 上下文，可各持一套皮肤）。
// 换肤不换字号：字体不动，几何按当前生效字号推导
void window::Impl::setTheme(const wg2::Theme& theme) {
	if(m_State->m_Handle) {
		m_State->m_Theme = theme;
		m_State->m_Theme.fontSize = m_State->m_TargetFontSize;
		wg2::detail::applyThemeToContext(m_State->m_ImGuiContext, m_State->m_Theme);
		m_State->wake();   // 新皮肤已生效：需要重绘一帧
	}
}

// 注册式快捷键：引擎每帧轮询（修饰键精确匹配，触发即回调；须在 run() 前注册）
void window::Impl::addShortcut(wg2::Key key, std::function<void()> fn,
	bool ctrl, bool shift, bool alt) {
	m_State->m_Shortcuts.push_back({key, ctrl, shift, alt, std::move(fn)});
}

// 追加辅助字体（声明式传参）：默认中文链（或自定义装载器）之后按 scale×基准字号装载，
// 装载时把句柄写回 out（可为空）；注册即重装字体集（同 setFontLoader 语义）
void window::Impl::addAuxFont(float scale, wg2::FontHandle* out) {
	m_State->m_AuxFonts.push_back({scale, out});
	m_State->m_FontCacheDirty = true;   // 辅助字体集合变化：下一帧重装字体集
	m_State->requestRescale(m_State->m_TargetFontSize);
}

// 查询已装载的辅助字体（index 按 addAuxFont 注册顺序；未装载返回空句柄）
wg2::FontHandle window::Impl::auxFont(std::size_t index) const {
	if(index >= m_State->m_AuxFonts.size()) return wg2::FontHandle{};
	return m_State->m_AuxFonts[index].baked;
}

// 自定义字体装入链（字号 → 装入字体，返回是否成功）。
// 设置后立即重装一次字体集（替换初始默认链）；loader 须在调用方保持有效。
void window::Impl::setFontLoader(std::function<bool(float)> loader) {
	m_State->m_FontLoader = std::move(loader);
	m_State->m_FontCacheDirty = true;   // 装入链变化：下一帧重装字体集
	m_State->requestRescale(m_State->m_TargetFontSize);
}

void window::Impl::setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources) {
	auto& fallbacks = role == wg2::FontRole::Ui ? m_State->m_UiFallbacks : m_State->m_MonoFallbacks;
	fallbacks = std::move(sources);
	m_State->m_FontCacheDirty = true;
	m_State->wake();
}

// 自适应总开关（默认关，测试保持确定性）
void window::Impl::setAutoScaleFont(bool on) { m_State->m_AutoScaleFont = on; }

// 关闭前回调（窗口销毁前调用一次；保存窗口布局等需要句柄的场景用）
void window::Impl::setOnClose(std::function<void()> fn) { m_State->m_OnClose = std::move(fn); }

// 每帧逻辑：引擎在 user UI 之前分发（布局之前执行 → 本帧几何用得到新状态）
void window::Impl::addFrameFn(std::function<void()> fn) {
	m_State->m_FrameFns.push_back(std::move(fn));
}

// 文件对话框托管：引擎每帧 poll；返回 true（已有结果写出）时唤醒一帧
void window::Impl::addFileWatcher(std::function<bool()> watcher) {
	m_State->m_FileWatchers.push_back(std::move(watcher));
}

// 系统文件拖入：注册回调（路径列表）；回调在 UI 线程（GLFW 事件分发）里调用
void window::Impl::setDropFn(std::function<void(std::vector<std::string>)> fn) {
	m_State->m_DropFn = std::move(fn);
}

// 子窗口挂载到父窗口：父窗口关闭 → 子窗口跟随关闭；子窗口点 X = 隐藏（生命周期随父）。// 父窗口持有子窗口的共享引用——应用侧的窗口对象可以是局部变量
void window::Impl::addChild(std::shared_ptr<window::Impl> child) {
	if(!child || child.get() == this) return;
	m_State->m_Children.push_back(std::move(child));
	if(GLFWwindow* ch = m_State->m_Children.back()->m_State->m_Handle) {
		glfwSetWindowCloseCallback(ch, hideOnCloseCallback);   // 子窗口 X = 隐藏
	}
}

// ---- 显示 / 隐藏 / 关闭请求 ----

void window::Impl::show() {
	if(GLFWwindow* h = m_State->m_Handle) glfwShowWindow(h);
	m_State->wake();   // 重新显示：必须重绘一帧
}

void window::Impl::hide() {
	if(GLFWwindow* h = m_State->m_Handle) glfwHideWindow(h);
	m_State->wake();
}

void window::Impl::requestClose() {
	// 请求关闭（不立即销毁）：下一轮引擎循环才真正关闭并清理，帧内调用安全
	if(GLFWwindow* h = m_State->m_Handle) glfwSetWindowShouldClose(h, true);
	m_State->wake();   // 唤醒引擎，尽快走关闭清理
}

void window::Impl::setCloseHides(bool on) {
	// X 按钮语义：true = 只隐藏（检查器/否决模式），false = 默认请求关闭
	if(GLFWwindow* h = m_State->m_Handle) {
		glfwSetWindowCloseCallback(h, on ? hideOnCloseCallback : nullptr);
	}
}

// ---- 帧率 / 垂直同步 / 连续渲染 ----

void window::Impl::setVsync(bool on) {
	m_State->m_Vsync = on;
	if(m_State->m_Handle) {
		glfwMakeContextCurrent(m_State->m_Handle);
		glfwSwapInterval(on ? 1 : 0);
	}
}

void window::Impl::setFrameLimit(float fps) {
	m_State->m_FrameLimitFps = fps > 0.0f ? fps : 0.0f;
}
float window::Impl::frameLimit() const { return m_State->m_FrameLimitFps; }

bool window::Impl::continuousRendering() const { return m_State->m_ContinuousRendering; }
void window::Impl::setContinuousRendering(bool on) { m_State->m_ContinuousRendering = on; }

// 请求下一帧（事件驱动渲染）：应用层在异步任务完成、定时器到期等「非输入引起的变化」后调用
void window::Impl::wake() { m_State->wake(); }

// ============================================================================
// window::Impl —— 窗口位置/尺寸持久化（原 window 成员函数，逻辑逐行迁移）
// ============================================================================

WindowLayout window::Impl::layoutState() const {
	WindowLayout l;
	if(!m_State->m_Handle) return l;
	glfwGetWindowPos(m_State->m_Handle, &l.x, &l.y);
	glfwGetWindowSize(m_State->m_Handle, &l.width, &l.height);
	l.maximized = glfwGetWindowAttrib(m_State->m_Handle, GLFW_MAXIMIZED) != 0;
	return l;
}

// 布局合法性：尺寸必须为正，且「标题栏」要落在某个显示器的工作区内、窗口主体至少露出一点。
// 坏数据（例如全 0 的 layout.txt）或换了分辨率/拔掉显示器后的越界位置都判为不可达，
// 避免窗口被恢复到屏幕外、标题栏点不到导致无法拖动。
bool window::Impl::layoutReachable(const WindowLayout& l) const {
	if(!m_State->m_Handle) return false;
	if(l.width <= 0 || l.height <= 0) return false;
	int fl = 0, ft = 0, fr = 0, fb = 0;
	glfwGetWindowFrameSize(m_State->m_Handle, &fl, &ft, &fr, &fb);
	const int wx = l.x - fl;                 // glfw 位置是客户区左上角，换成含边框的整窗矩形
	const int wy = l.y - ft;
	const int ww = l.width + fl + fr;
	const int wh = l.height + ft + fb;
	const int th = std::max(1, ft);          // 标题栏高度
	int count = 0;
	GLFWmonitor** monitors = glfwGetMonitors(&count);
	if(!monitors) return false;
	for(int i = 0; i < count; ++i) {
		int mx = 0, my = 0, mw = 0, mh = 0;
		glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
		const int ix = std::max(wx, mx);
		const int ax = std::min(wx + ww, mx + mw);
		const bool title_in = wy >= my && wy + th <= my + mh && ax - ix >= 160;
		const bool body_in = wy + wh > my && wy < my + mh;
		if(title_in && body_in) return true;
	}
	return false;
}

// 没有可用布局时把窗口居中到主显示器工作区：保证标题栏可见、可拖动
void window::Impl::centerOnPrimaryMonitor() {
	if(!m_State->m_Handle) return;
	GLFWmonitor* mon = glfwGetPrimaryMonitor();
	if(!mon) return;
	int mx = 0, my = 0, mw = 0, mh = 0;
	glfwGetMonitorWorkarea(mon, &mx, &my, &mw, &mh);
	int ww = 0, wh = 0;
	glfwGetWindowSize(m_State->m_Handle, &ww, &wh);
	glfwSetWindowPos(m_State->m_Handle,
		mx + std::max(0, (mw - ww) / 2), my + std::max(0, (mh - wh) / 2));
}

void window::Impl::restoreLayout(const WindowLayout& l) {
	if(!m_State->m_Handle) return;
	if(l.maximized) {
		glfwMaximizeWindow(m_State->m_Handle);
		return;
	}
	if(l.width > 0 && l.height > 0) glfwSetWindowSize(m_State->m_Handle, l.width, l.height);
	if(layoutReachable(l)) {
		glfwSetWindowPos(m_State->m_Handle, l.x, l.y);
	} else {
		centerOnPrimaryMonitor();   // 尺寸/位置越界：不套用不可见的位置，改成居中（标题栏可见）
	}
}

// ============================================================================
// Mk::window —— 构造函数（原 window.h 的 window(...) 主体）
// ============================================================================
// 建窗失败（GLFW/GLAD 初始化失败）时保持空共享状态：所有窗口 API 安全空转，
// 窗口不注册进引擎，应用用 valid() 判断并跳过 UI 启动流程（MainWindow 已处理）。
window::window(const char* title, int width, int height) : m_Impl(std::make_shared<Impl>()) {
	m_Impl->create(title ? std::string_view(title) : std::string_view{}, width, height);
	// 创建窗口后自动注册到全局引擎（引擎与调用方共享窗口状态）
	if(m_Impl->valid()) {
		Mk::mkui<window>::RegistrationWindow().Registration(m_Impl);
	}
}

// ============================================================================
// Mk::workAreaSize —— 窗口默认尺寸（原 window.h 末尾的 inline 版本）
// ============================================================================
// 窗口默认尺寸 = 主显示器工作区百分比（上限 maxW×maxH）：
// 小屏不超出工作区、大屏饱满；取不到显示器信息时退回上限值
std::pair<int, int> workAreaSize(float fracW, float fracH, int maxW, int maxH) {
	GLFWmonitor* m = glfwGetPrimaryMonitor();
	if(!m) return {maxW, maxH};
	int wx = 0, wy = 0, ww = 0, wh = 0;
	glfwGetMonitorWorkarea(m, &wx, &wy, &ww, &wh);
	if(ww <= 0 || wh <= 0) return {maxW, maxH};
	return {std::min(maxW, static_cast<int>(ww * fracW)), std::min(maxH, static_cast<int>(wh * fracH))};
}

} // namespace Mk
