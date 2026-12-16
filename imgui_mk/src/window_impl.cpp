module;

#include "frame_stats.h"
#include "native_texture.h"
#include "sdl_window.h"
#include "native_calls.h"

#include <cstdio>    // std::fprintf / stdout：帧统计与诊断输出（沿用原 window.h 的 %格式）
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
#endif

module mkui;

import std;
import :types;
import :backend;
import :style;
import :widget;
import :layout;
import :window_layout;
import :controls_dock;
import :events;
import :window;

namespace Mk {

bool wg2::detail::readPanelKey(std::istream& in, std::string& key) {
	return bool(in >> std::quoted(key));
}

namespace {

// ============ 1ms 定时器精度（原 window.h TimerResolution）============
// Windows 默认定时器粒度约 15.6ms，SDL_WaitEventTimeout / sleep_for 的等待会被拉长到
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
// SDL 回调由系统/SDL 在任意窗口的消息里触发，回调内部必须显式切到自己的上下文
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

namespace platform {
using Handle = SDL_Window;
constexpr auto size = SDL_GetWindowSize;
constexpr auto pixels = SDL_GetWindowSizeInPixels;
constexpr auto setSize = SDL_SetWindowSize;
constexpr auto setPos = SDL_SetWindowPosition;
constexpr auto show = SDL_ShowWindow;
constexpr auto hide = SDL_HideWindow;
constexpr auto maximize = SDL_MaximizeWindow;
constexpr auto destroy = SDL_DestroyWindow;
void activate(Handle*) {}

// SDL 桌面位置使用客户区原点。标题栏和边框按当前宿主的实际尺寸计算。
bool reachable(Handle* handle, const WindowLayout& rect, const SDL_Rect& work) {
	int left{}, top{}, right{}, bottom{};
	SDL_GetWindowBordersSize(handle, &top, &left, &bottom, &right);
	const int from = std::max(rect.x - left, work.x);
	const int to = std::min(rect.x + rect.width + right, work.x + work.w);
	return to - from >= std::min(160, rect.width) && rect.y - top >= work.y
		&& rect.y < work.y + work.h && rect.y + rect.height > work.y;
}

void center(Handle* handle, const SDL_Rect& work, const SDL_Rect& anchor) {
	int width{}, height{}, left{}, top{}, right{}, bottom{};
	size(handle, &width, &height);
	SDL_GetWindowBordersSize(handle, &top, &left, &bottom, &right);
	if (!top) top = 32;
	auto place = [](int pos, int span, int start, int length, int leading, int trailing, int extent) {
		const int low = std::max(pos, start);
		const int high = std::min(pos + span, start + length);
		const int desired = high > low ? low + (high - low - extent) / 2 : start + (length - extent) / 2;
		return std::clamp(desired, start + leading, std::max(start + leading, start + length - extent - trailing));
	};
	setPos(handle, place(anchor.x, anchor.w, work.x, work.w, left, right, width),
		place(anchor.y, anchor.h, work.y, work.h, top, bottom, height));
}
}

} // namespace

// ============================================================================
// window::Impl::State —— 全部原生状态（原 window.h 的 class window::Impl 字段 + 实现）
// ============================================================================
// 定义在实现单元里：window.cppm 只留 struct State; 前向声明 + unique_ptr<State>，
// 因此公开模块文件集不需要 SDL/ImGui 头，使用方也看不到这些成员。
struct window::Impl::State {
	// —— 原生句柄 / 上下文 ——
	platform::Handle* m_Handle = nullptr;
	bool m_Acquired{};
	std::unique_ptr<mkui_native::SdlEvents> m_Events = std::make_unique<mkui_native::SdlEvents>();
	window* m_Logical{};
	std::optional<Embedded> m_Dock;
	std::optional<ChildPlacement> m_Pending;
	std::unique_ptr<State> m_Retiring, m_Preparing;
	std::pair<int, int> m_PrepareSize{};
	bool m_Wanted{}, m_Released{}, m_Modal{}, m_Active = true;
	std::uint64_t m_ModalOrder{};
	SDL_WindowID m_PreviousFocus{};
	WindowId m_Selected{};
	std::weak_ptr<Impl> m_Focused;
	std::string m_Key;
	std::string m_Restore;
	std::optional<WindowLayout> m_NextLayout;
	std::vector<WindowId> m_Tabs;
	bool m_TabsDirty = true;
	wg2::DockSpace m_Group;
	wg2::Rect m_Bounds{};
	double m_NextUpdate{};
	State* parent() const {
		auto p = m_Parent.lock();
		return p ? p->m_State.get() : nullptr;
	}
	State* host() {
		auto* s = this;
		while (s->m_Dock && s->parent()) s = s->parent();
		return s;
	}
	State* root() {
		auto* s = this;
		while (s->parent()) s = s->parent();
		return s;
	}
	State* modal() {
		State* result = m_Modal && m_Wanted && !m_CloseRequested ? this : nullptr;
		for (auto& c : m_Children) {
			auto* candidate = c->m_State->modal();
			if (candidate && (!result || candidate->m_ModalOrder > result->m_ModalOrder)) result = candidate;
		}
		return result;
	}
	State* findNative(SDL_WindowID id) {
		if (m_Handle && SDL_GetWindowID(m_Handle) == id) return this;
		for (auto& c : m_Children)
			if (auto* found = c->m_State->findNative(id)) return found;
		return nullptr;
	}
	void restoreFocus() {
		auto* target = m_PreviousFocus ? root()->findNative(std::exchange(m_PreviousFocus, 0)) : nullptr;
		if (!target || !target->visible() || !target->acceptsInput()) target = root()->modal();
		if (!target) target = parent();
		if (target && target->visible() && target->acceptsInput()) SDL_RaiseWindow(target->host()->m_Handle);
	}
	bool acceptsInput() {
		auto* top = root()->modal();
		if (!top) return true;
		for (auto* s = this; s; s = s->parent()) if (s == top) return true;
		return false;
	}
	mkui_native::Renderer* m_Renderer{};
	ImGuiContext* m_ImGuiContext = nullptr;
	std::shared_ptr<wg2::detail::UiQueue> m_Posts;
	bool m_CloseRequested = false;
	bool m_Destroying = false;
	bool m_InFrame = false, m_Deciding = false;
	bool m_Shown = false;
	int m_Width = 0, m_Height = 0;
	WindowHooks m_Hooks;
	double m_InputAt = 0, m_DispatchAt = 0, m_RetryAt = 0;
	double m_StatInputMs = 0;
	int m_InputFrames = 0;

	// —— 窗口级内容布局：直接子项登记 / 布局策略 / 四边内边距 ——
	// 每帧由 render() 在 user UI 之后驱动：测量、排列、裁剪并绘制所有直接子项。
	wg2::detail::WindowLayoutEngine m_Layout;

	// —— 注册式每帧机制（引擎在 user UI 之前统一分发）——
	struct Shortcut {
		wg2::Key key = wg2::Key::Unknown;
		bool ctrl = false, shift = false, alt = false;
		std::function<void()> fn;
	};
	std::vector<Shortcut> m_Shortcuts;                    // 快捷键轮询（addShortcut 注册）
	std::vector<std::weak_ptr<std::function<void()>>> m_FileWatchers;
	std::deque<std::function<void()>> m_FrameFns;        // 应用每帧逻辑（onFrame 注册，user UI 之前分发）
	using DropFn = std::function<void(std::vector<std::string>)>;
	std::shared_ptr<DropFn> m_DropFn;   // 系统文件拖入（onFilesDropped 注册）

	struct AuxFont { float scale = 1.0f; wg2::FontHandle* out = nullptr; wg2::FontHandle baked{}; };   // 追加字体（装载字体集时写回 baked 与 out）
	std::vector<AuxFont> m_AuxFonts;
	// ImFontConfig 借用范围表直到字体清除。各宿主独立持有，并随图集一起移交。
	std::vector<wg2::Glyph> m_GlyphRanges;
	std::weak_ptr<window::Impl> m_Parent;
	std::vector<std::shared_ptr<window::Impl>> m_FrameChildren;
	std::vector<std::shared_ptr<window::Impl>> m_Children;   // 父窗口关闭时先释放子窗口

	// —— 运行时字号自适应状态（见 rescale/processAdaptiveScaling）——
	// ImGui 1.92 起字体图集是动态的：按「请求字号」即时栅格化，改 style.FontScaleMain 就能
	// 无级缩放且始终清晰——不重建图集、不拉伸位图、没有"档位"概念（旧版拉伸位图会糊）。
	wg2::Theme m_Theme;                       // 当前已应用主题（字号 = 当前生效字号）
	bool m_ThemeDirty{}, m_GlyphsDirty{};
	float m_BaseFontSize = 0.0f;              // 设计字号（构造字号 / 构造时窗口 contentScale）
	float m_ContentScale = 1.0f;              // 当前窗口所在显示器缩放（跨屏时由回调更新）
	float m_RefW = 0.0f, m_RefH = 0.0f;       // 构造时窗口尺寸：尺寸比例基准（该尺寸下比例 = 1.0）
	float m_FontPx = 0.0f;                    // 装入字体用的像素字号（FontScaleMain 的分母基准）
	float m_TargetFontSize = 0.0f;            // 当前生效字号（px）= 基准字号 × FontScaleMain
	int m_LastViewportW{}, m_LastViewportH{};
	float m_PendingScale = 0.0f;              // >0：contentScale 回调置位，帧内安全处理
	float m_PendingRescale = -1.0f;           // >0：显式请求字号（帧内安全时机执行）
	std::vector<std::weak_ptr<const wg2::LayoutSubscription>> m_LayoutObservers;
	std::optional<ScalePolicy> m_ScalePolicy;
	ClientSizeLimits m_Limits;
	ClientPixels m_AppliedUnits{};
	bool m_LimitDirty{};
	bool m_AutoScaleFont = false;             // 自适应总开关（跨屏 DPI + 尺寸比例）
	unsigned long long m_FrameIndex = 0;      // 已渲染帧数（1 起）
	std::function<bool(float)> m_FontLoader;  // 字号 → 装入字体；空 = 默认 CJK 链
	std::vector<wg2::FontSource> m_UiFallbacks;
	std::vector<wg2::FontSource> m_MonoFallbacks;
	bool m_FontCacheDirty = false;            // loader/辅助字体变化：下一帧重装字体集

	bool m_Vsync = true;                      // 垂直同步开关（默认开；setVsync 可运行时切换）
	// 帧率上限（fps；<= 0 表示不限制）：默认 = 主显示器刷新率。
	// vsync 在窗口化合成 / 混合显卡 / 驱动设置下可能不生效（实测 swap 立即返回），
	// 此时没有上限的循环会空转到几千 fps 白烧一个核；引擎在每轮渲染后按此节拍等待。
	float m_FrameLimitFps = 60.0f;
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
	bool defaultFontLoader(float fontSize) {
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
		const ImWchar* ranges = m_GlyphRanges.data();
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
			mono = io.Fonts->AddFontDefaultBitmap(&cfg);
		}
		static const char* kCjkFonts[] = {
			"C:\\Windows\\Fonts\\msyh.ttc",
			"C:\\Windows\\Fonts\\simhei.ttf",
		};
		for(const char* path : kCjkFonts) {
			if(!exists(path)) continue;
			ImFontConfig merge;
			merge.MergeMode = true;
			if(addFontFromFile(path, px, &merge, m_GlyphRanges.data())) break;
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
		if (m_Dock) host()->m_ThemeDirty = true;
		wake();   // 字号变更在下一帧顶部执行：必须保证有下一帧
	}

	// ============ 字号自适应 ============

	// 当前窗口尺寸比例：构造尺寸 = 1.0，夹在 0.70~1.60（宽而矮的窗口取较小者，不会放大到溢出）
	float sizeRatio(int w, int h) const {
		const float ratioW = m_RefW > 0.0f ? static_cast<float>(w) / m_RefW : 1.0f;
		const float ratioH = m_RefH > 0.0f ? static_cast<float>(h) / m_RefH : 1.0f;
		return std::clamp(std::min(ratioW, ratioH), 0.70f, 1.60f);
	}

	// 内嵌窗口共用原生宿主的图集。主窗口的范围只合并一次，浮窗另建图集。
	void collectGlyphs(std::vector<wg2::Glyph>& extra, bool& hasDefaults) const {
		if (m_Logical->glyphs_ || !std::exchange(hasDefaults, true)) {
			const auto ranges = m_Logical->extraGlyphs();
			extra.insert(extra.end(), ranges.begin(), ranges.end());
		}
		for (const auto& child : m_Children) {
			if (child->embedded() && !child->shouldClose())
				child->m_State->collectGlyphs(extra, hasDefaults);
		}
	}

	// —— 字体装入（ImGui 1.92 动态图集）——
	// 1.92 起字体图集按「请求字号」即时栅格化（ImFontBaked 池，带回收），
	// 所以整个窗口生命周期只需装入一次字体：字号变化只改 style.FontScaleMain。
	// 换装入链 / 增删辅助字体属于一次性装配动作，走 loadFontSet 重装。
	void loadFontSet(float px, const State& logical) {
		if(px <= 0.0f) return;
		std::vector<wg2::Glyph> extra;
		bool hasDefaults = false;
		logical.collectGlyphs(extra, hasDefaults);
		auto ranges = wg2::detail::buildGlyphRanges(extra);
		m_GlyphsDirty = false;
		if (!m_FontCacheDirty && m_GlyphRanges == ranges) return;
		m_FontCacheDirty = false;
		ImGuiIO& io = ImGui::GetIO();
		// 只清字体、不动纹理：上游建议换字体用 ClearFonts()（Clear() 会丢弃纹理更新队列）
		io.Fonts->ClearFonts();
		m_GlyphRanges = std::move(ranges);
		wg2::detail::bumpFontGeneration();    // ImFont 地址会复用：跨帧文本度量缓存作废
		wg2::detail::bumpCacheGeneration();   // 已录制几何（字体 UV/字宽）作废
		m_FontPx = px;
		if(m_FontLoader) m_FontLoader(px);
		else defaultFontLoader(px);
		ImFontConfig defaultConfig;
		defaultConfig.SizePixels = px;
		ImFont* main = io.Fonts->Fonts.empty() ? io.Fonts->AddFontDefaultVector(&defaultConfig) : io.Fonts->Fonts[0];
		if (main) mergeFontFallbacks(main, m_UiFallbacks);
		io.FontDefault = main;
		for(auto& aux : m_AuxFonts) {
			aux.baked = loadMonoFont(px * aux.scale);
			if(aux.out) *aux.out = aux.baked;
		}
		// 基准字号 = 装入字号；之后的缩放全部走 FontScaleMain（按需栅格化 → 不糊）
		ImGui::GetStyle().FontSizeBase = m_FontPx;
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

	// 帧内自适应处理（render 顶部，上下文 已切到本窗口，NewFrame 之前）：
	// 同帧 DPI 与显式字号变更共用新屏幕的基准，避免先用旧比例裁剪再放大。
	void processAdaptiveScaling() {
		if (m_FontCacheDirty || m_GlyphsDirty) loadFontSet(m_FontPx, *this);
		if (std::exchange(m_ThemeDirty, false)) {
			m_Theme = m_Logical->theme().withFontSize(m_TargetFontSize);
			wg2::detail::applyThemeToContext(m_ImGuiContext, m_Theme);
		}
		int w{}, h{};
		platform::size(m_Handle, &w, &h);
		if (m_PendingScale > 0.f) {
			// 系统可能仅改变 DPI。只有客户区也随之改变时才重标定尺寸基准，
			// 否则尺寸自适应会抵消本次 DPI 缩放。
			if (w != m_LastViewportW || h != m_LastViewportH) {
				const float k = m_PendingScale / m_ContentScale;
				m_RefW *= k;
				m_RefH *= k;
			}
			m_ContentScale = std::exchange(m_PendingScale, 0.f);
		}
		m_LastViewportW = w;
		m_LastViewportH = h;
		if (m_ScalePolicy) {
			auto& p = *m_ScalePolicy;
			const float base = p.designFontSize * (p.followDpi ? m_ContentScale : 1.f)
				* (p.scaleWithWindow ? sizeRatio(w, h) : 1.f);
			if (m_PendingRescale > 0.f) p.userScale = std::exchange(m_PendingRescale, -1.f) / base;
			applyFontSize(base * p.userScale);
			return;
		}
		if (!m_AutoScaleFont && m_PendingRescale <= 0.f) return;
		const float factor = m_ContentScale * sizeRatio(w, h);
		if (m_PendingRescale > 0.f) m_BaseFontSize = std::exchange(m_PendingRescale, -1.f) / factor;
		applyFontSize(m_BaseFontSize * factor);
	}

	// ============ 帧调度 ============

	// 唤醒：本窗口需要产出新帧（输入事件 / 状态变化 / 应用主动 requestFrame）。
	// 同时开一个短保活窗口：悬停动画、延迟工具提示、ImGui 内部计时都需要"事件之后再画几帧"。
	void wake() {
		m_NeedsRedraw = true;
		m_KeepAliveUntil = wg2::backend::Now() + kKeepAliveSeconds;
		if (m_Dock && parent() && visible()) host()->wake();
	}
	// 空闲期是否还有必须跑的每帧逻辑（onFrame / 文件对话框轮询）。
	// 没有的话完全不推进 ImGui 帧 —— 关键：空闲 tick 若只提交主窗口、不提交
	// BeginChild 子窗口，会让子窗口 WasActive 变 false，下一帧 FindHoveredWindowEx
	// 直接跳过它 → 导航栏等子窗口内的控件点击/悬停全部失效。
	bool hasIdleWork() const { return !m_FrameFns.empty(); }
	double nextUpdate() const {
		double due = hasIdleWork() ? m_IdleNext : std::numeric_limits<double>::infinity();
		if (m_Dock && m_ContinuousRendering) due = std::min(due, m_NextUpdate);
		for (const auto& child : m_Children)
			if (child->embedded() && child->visible() && child->m_State->m_Bounds.w > 0 && child->m_State->m_Bounds.h > 0) due = std::min(due, child->m_State->nextUpdate());
		return due;
	}

	// 本窗口当前是否需要新帧：显式请求，或处于交互保活窗口内
	bool needsFrame() const {
		if(m_ForceRedraw || m_ContinuousRendering) return true;   // 连续渲染 / 基准对比
		return m_NeedsRedraw || (m_KeepAliveUntil > 0.0 && wg2::backend::Now() < m_KeepAliveUntil);
	}

	// 帧统计：每 kStatWindow 帧打印一行（仅 MKUI_FRAME_STATS=1 时输出）
	void accumulateStats(double buildMs, double submitMs, long long vtx) {
		const double now = wg2::backend::Now();
		if(m_StatLastRedraw > 0.0) m_StatIntervalMs += (now - m_StatLastRedraw) * 1000.0;
		m_StatLastRedraw = now;
		m_StatBuildMs += buildMs;
		m_StatSubmitMs += submitMs;
		if (m_InputAt > 0) {
			m_StatInputMs += (now - m_InputAt) * 1000;
			m_InputAt = 0;
			++m_InputFrames;
		}
		m_StatVtx += vtx;
		if (!wg2::detail::layoutSample) m_StatTextMiss += static_cast<long long>(wg2::detail::takeTextMeasureMisses());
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
			mkui_native::frameStat(stdout, "[mkui][%s] frames=%d skipped=%d interval=%.2fms build=%.2fms publish=%.2fms inputToPublish=%.2fms vtx=%.0f textmiss=%.1f geom=%.1f/%.1f limit=%.0ffps\n",
				m_Title.c_str(), m_StatFrames, m_StatSkips,
				m_StatIntervalMs / n, m_StatBuildMs / n, m_StatSubmitMs / n, m_StatInputMs / std::max(1, m_InputFrames),
				static_cast<double>(m_StatVtx) / n,
				static_cast<double>(m_StatTextMiss) / n,
				static_cast<double>(m_StatCacheHit) / n, static_cast<double>(m_StatCacheMiss) / n,
				static_cast<double>(m_FrameLimitFps));
		}
		m_StatFrames = 0;
		m_StatSkips = 0;
		m_StatIntervalMs = 0.0;
		m_StatBuildMs = 0.0;
		m_StatSubmitMs = m_StatInputMs = 0.0;
		m_InputFrames = 0;
		m_StatVtx = 0;
		m_StatTextMiss = 0;
		m_StatCacheHit = 0;
		m_StatCacheMiss = 0;
	}

	// SDL 窗口坐标与帧缓冲像素可能不同。下限向上取整，工作区扣除实际边框。
	void applyClientMinimum() {
		if (!m_Handle || m_Dock) return;
		const auto flags = SDL_GetWindowFlags(m_Handle);
		if (flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) {
			m_LimitDirty = true;
			return;
		}
		const float density = SDL_GetWindowPixelDensity(m_Handle);
		SDL_Rect area{};
		if (density <= 0 || !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(m_Handle), &area)) {
			m_LimitDirty = true;
			return;
		}
		int top{}, left{}, bottom{}, right{};
		SDL_GetWindowBordersSize(m_Handle, &top, &left, &bottom, &right);
		const ClientPixels usable{std::max(1, area.w - left - right), std::max(1, area.h - top - bottom)};
		const auto units = [density](int px, int fallback, int limit) {
			return px ? int(std::clamp(std::ceil(px / density), 1.f, float(limit))) : std::min(fallback, limit);
		};
		const auto requested = m_Limits.requested;
		const ClientPixels value{units(requested.width, 100, usable.width), units(requested.height, 60, usable.height)};
		auto pixels = [density](ClientPixels size) {
			return ClientPixels{int(std::lround(size.width * density)), int(std::lround(size.height * density))};
		};
		m_Limits.available = pixels(usable);
		if (value != m_AppliedUnits) {
			if (!SDL_SetWindowMinimumSize(m_Handle, value.width, value.height))
				throw std::runtime_error(SDL_GetError());
			m_AppliedUnits = value;
		}
		m_Limits.effective = pixels(value);
		int w{}, h{};
		if (platform::size(m_Handle, &w, &h) && (w < value.width || h < value.height))
			platform::setSize(m_Handle, std::max(w, value.width), std::max(h, value.height));
		m_LimitDirty = false;
	}

	// ============ 建窗（window 构造调用）============
	// 原生后端初始化失败时保持无效状态（m_Handle == nullptr），
	// 由调用方用 window::valid() 判断并安全早退。
	void create(const State& logical, std::string_view title, int width, int height, bool prepareAsync = false) {
		m_Title = std::string(title);
		m_StatsOn = std::getenv("MKUI_FRAME_STATS") != nullptr;   // 帧统计：确认瓶颈在构建还是等 vsync
		m_ForceRedraw = std::getenv("MKUI_FORCE_REDRAW") != nullptr;   // 基准对比：每帧全量重绘
		// 帧率上限默认 = 主显示器刷新率（取不到时 60）：保证活跃时也不会空转到几千 fps
		m_FrameLimitFps = 60.0f;
		if (!wg2::backend::AcquireWindowBackend()) {
			std::fprintf(stderr, "[mkui] SDL Vulkan init: %s\n", SDL_GetError());
			return;
		}
		const auto begin = m_StatsOn ? wg2::backend::Now() : 0;
		m_Handle = SDL_CreateWindow(m_Title.c_str(), width, height,
			SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
		if (!m_Handle) {
			std::fprintf(stderr, "[mkui] SDL window: %s\n", SDL_GetError());
			wg2::backend::ReleaseWindowBackend(true);
			return;
		}
		const auto native = m_StatsOn ? wg2::backend::Now() : 0;
		m_Acquired = true;
		if (this != &logical) m_Limits.requested = logical.m_Limits.requested;
		applyClientMinimum();
		if (auto* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(m_Handle)); mode && mode->refresh_rate > 0)
			m_FrameLimitFps = mode->refresh_rate;
		if(const char* env = std::getenv("MKUI_FRAME_LIMIT")) {   // 压测/对比：覆盖帧率上限
			const float fps = static_cast<float>(std::atof(env));
			if(fps > 0.0f) m_FrameLimitFps = fps;
		}

		IMGUI_CHECKVERSION();
		m_ImGuiContext = ImGui::CreateContext();
		ImGui::SetCurrentContext(m_ImGuiContext);

		// 键盘导航（Tab/方向键/回车）与平台 IME 候选框定位
		ImGui::GetIO().IniFilename = nullptr;
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

		// 候选宿主也从逻辑窗口取配置，不能用刚创建的空宿主推断继承关系。
		m_Theme = logical.m_Logical->theme();
		const wg2::Theme& theme = m_Theme;

		// 自适应状态初始化（先算 contentScale：设计字号由它归一）：
		//   设计字号 = 构造字号 / 本窗口所在显示器的 contentScale（剥离 scaledForMonitor 预乘）
		//   比例基准 = 构造时的窗口尺寸（此后按尺寸比例无级缩放，构造尺寸下比例恒为 1.0）
		{
			int w0 = 0, h0 = 0;
			platform::size(m_Handle, &w0, &h0);
			m_LastViewportW = w0;
			m_LastViewportH = h0;
			m_RefW = w0 > 0 ? static_cast<float>(w0) : 1.0f;
			m_RefH = h0 > 0 ? static_cast<float>(h0) : 1.0f;
			m_ContentScale = std::max(mkui_native::platformCalls.scale(m_Handle), 0.01f);
		}
		// 按主题字号装入默认字体链（中文常用字形，见 defaultFontLoader）。
		// 1.92 动态图集按需栅格化：整个生命周期只装这一次，之后字号变化只改 FontScaleMain。
		loadFontSet(theme.fontSize, logical);
		m_BaseFontSize = theme.fontSize / m_ContentScale;
		m_TargetFontSize = theme.fontSize;

		// 应用默认主题（几何随 fontSize 等比），可用 setTheme 换肤
		wg2::detail::applyThemeToContext(m_ImGuiContext, theme);

		// 帧率上限依赖毫秒级等待：窗口存活期间提高定时器精度（全部关闭后恢复）
#ifdef _WIN32
		TimerResolution::acquire();
		m_TimerAcquired = true;
#endif

		const auto context = m_StatsOn ? wg2::backend::Now() : 0;
		const bool attached = mkui_native::attachSDL(m_Handle, *m_Events);
		const auto bound = m_StatsOn ? wg2::backend::Now() : 0;
		if (!attached || !(m_Renderer = mkui_native::createRenderer(m_Handle, prepareAsync))) {
			close();
			return;
		}
		if (m_StatsOn) mkui_native::frameStat(stderr, "[mkui] host create=%.3fms context=%.3fms attach=%.3fms renderer=%.3fms at=%.6f\n",
			(native - begin) * 1000, (context - native) * 1000, (bound - context) * 1000,
			(wg2::backend::Now() - bound) * 1000, begin);
	}

	// 准备完成前仍使用原宿主。每个逻辑窗口至多保留一份候选或退役资源。
	bool discardCandidate() {
		if (m_Preparing && !m_Preparing->close()) return false;
		m_Preparing.reset();
		return true;
	}

	bool prepareHost(int width, int height) {
		const std::pair size{width, height};
		if (m_Preparing && (size != m_PrepareSize || m_Preparing->m_CloseRequested) && !discardCandidate())
			return false;
		if (!m_Preparing) {
			m_PrepareSize = size;
			m_Preparing = std::make_unique<State>();
			m_Preparing->create(*this, m_Title, width, height, wg2::detail::runningUiLoop);
		}
		auto* renderer = m_Preparing->m_Renderer;
		if (!renderer || mkui_native::rendererFailed(renderer)) throw std::runtime_error("new host unavailable");
		return mkui_native::rendererReady(renderer);
	}

	// 只移交独占宿主资源。SDL 的属性指向堆上地址稳定的事件接收器。
	void swapHost(State& other) noexcept {
		using std::swap;
		swap(m_Handle, other.m_Handle);
		swap(m_NextLayout, other.m_NextLayout);
		swap(m_AppliedUnits, other.m_AppliedUnits);
		m_LimitDirty = true;
		swap(m_Acquired, other.m_Acquired);
		swap(m_ImGuiContext, other.m_ImGuiContext);
		swap(m_GlyphRanges, other.m_GlyphRanges);
		swap(m_Renderer, other.m_Renderer);
		swap(m_StatsOn, other.m_StatsOn);
		swap(m_ForceRedraw, other.m_ForceRedraw);
		swap(m_Events, other.m_Events);
		swap(m_ContentScale, other.m_ContentScale);
		swap(m_PendingScale, other.m_PendingScale);
		swap(m_LastViewportW, other.m_LastViewportW);
		swap(m_LastViewportH, other.m_LastViewportH);
		swap(m_RefW, other.m_RefW);
		swap(m_RefH, other.m_RefH);
		swap(m_FontPx, other.m_FontPx);
		swap(m_TargetFontSize, other.m_TargetFontSize);
		swap(m_BaseFontSize, other.m_BaseFontSize);
		swap(m_Theme, other.m_Theme);
		// 准备期间可能发生换肤、换字号或字形变更，在新宿主首帧重新读取。
		if (m_Handle) {
			m_ThemeDirty = true;
			m_FontCacheDirty = true;
		}
#ifdef _WIN32
		swap(m_TimerAcquired, other.m_TimerAcquired);
#endif
	}
	void migrateTextures(ImGuiContext* to) {
		mkui_native::TextureTransfer pending;
		stageTextures(pending, to);
		pending.commit();
	}
	void stageTextures(mkui_native::TextureTransfer& pending, ImGuiContext* to) {
		pending.stage(m_Logical, to);
		for (const auto& child : m_Children)
			if (child->embedded() && !child->shouldClose()) child->m_State->stageTextures(pending, to);
	}
	void hostChanged() {
		m_Layout.hostChanged();
		m_Bounds = {};
		m_InputAt = 0;
		for (const auto& child : m_Children)
			if (child->embedded() && !child->shouldClose()) child->m_State->hostChanged();
	}

	// 显示器排列改变后，即使旧坐标恰好落入另一台显示器，也优先返回原工作区。
	bool restoreDisplay(std::string_view name, const WindowLayout& rect) {
		if (name.empty()) return false;
		int count{};
		std::unique_ptr<SDL_DisplayID, decltype(&SDL_free)> displays(SDL_GetDisplays(&count), SDL_free);
		for (int i = 0; i < count; ++i) {
			const auto display = displays.get()[i];
			const auto* label = SDL_GetDisplayName(display);
			SDL_Rect area{};
			if (!label || name != label || !SDL_GetDisplayUsableBounds(display, &area)) continue;
			if (platform::reachable(m_Handle, rect, area)) platform::setPos(m_Handle, rect.x, rect.y);
			else platform::center(m_Handle, area, area);
			return true;
		}
		return false;
	}

	void centerOnParent() {
		auto* p = parent();
		auto* native = p->host()->m_Handle;
		SDL_Rect anchor{}, work{};
		SDL_GetWindowPosition(native, &anchor.x, &anchor.y);
		SDL_GetWindowSize(native, &anchor.w, &anchor.h);
		if (p->m_Dock && p->m_Bounds.w > 0 && p->m_Bounds.h > 0) {
			anchor.x += int(p->m_Bounds.x);
			anchor.y += int(p->m_Bounds.y);
			anchor.w = int(p->m_Bounds.w);
			anchor.h = int(p->m_Bounds.h);
		}
		if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(native), &work))
			platform::center(m_Handle, work, anchor);
	}

	// ============ 关闭 ============

	// 先使投递端失效。子窗口的原生资源由引擎各自清理，避免嵌套销毁上下文。
	void setVisible(bool shown) {
		if (m_CloseRequested || m_Wanted == shown) return;
		if (!shown && m_Handle && m_Renderer) mkui_native::pollRenderer(m_Renderer, false, 0, 0);
		if (shown && m_Modal && parent() && !parent()->visible()) return;
		static std::uint64_t sequence{};
		m_Wanted = shown;
		if (shown && m_Modal) {
			m_ModalOrder = ++sequence;
			if (auto* focus = SDL_GetKeyboardFocus()) m_PreviousFocus = SDL_GetWindowID(focus);
		}
		if (shown && isTab() && parent()) parent()->m_Selected = m_Logical->id();
		if (m_Handle) {
			if (shown) platform::show(m_Handle);
			else {
				m_Events->resetInput = true;
				if (SDL_TextInputActive(m_Handle)) SDL_StopTextInput(m_Handle);
				platform::hide(m_Handle);
			}
		}
		if (!shown) {
			releaseInput();
			hideModals();
		}
		if (m_Dock && parent()) {
			parent()->m_TabsDirty = true;
			parent()->wake();
		}
		if (m_Modal) {
			root()->refreshInput();
			if (!shown) restoreFocus();
		}
		wake();
	}
	void releaseInput() {
		m_Layout.releaseInput();
		for (auto& child : m_Children)
			if (child->embedded()) child->m_State->releaseInput();
	}
	void hideModals() {
		for (auto& child : m_Children) {
			auto& c = *child->m_State;
			if (c.m_Modal) c.setVisible(false);
			else c.hideModals();
		}
	}
	void refreshInput() {
		if (m_Handle) {
			m_Events->blocked = !acceptsInput();
			if (m_Events->blocked) m_Events->resetInput = true;
			if (m_Events->blocked && SDL_TextInputActive(m_Handle)) SDL_StopTextInput(m_Handle);
			wake();
		}
		for (auto& c : m_Children) c->m_State->refreshInput();
	}
	void beginClose() {
		if (m_CloseRequested) return;
		m_CloseRequested = true;
		if (m_Posts) m_Posts->stop();
		m_Pending.reset();
		for (const auto& child : m_Children) child->m_State->beginClose();
		if (m_Logical && parent()) {
			if (m_Dock) host()->m_GlyphsDirty = true;
			parent()->m_TabsDirty = true;
			parent()->wake();
			if (m_Modal && m_Wanted) {
				root()->refreshInput();
				restoreFocus();
			}
		}
	}
	CloseAction decide() {
		if (m_Deciding || m_CloseRequested) return CloseAction::Reject;
		auto action = CloseAction::Close;
		if (m_Hooks.closeRequest) {
			m_Deciding = true;
			try { auto fn = m_Hooks.closeRequest; action = fn(); }
			catch (...) { action = CloseAction::Reject; }
			m_Deciding = false;
		}
		return action;
	}
	void requestClose() {
		auto action = decide();
		if (action == CloseAction::Hide) setVisible(false);
		else if (action == CloseAction::Close) beginClose();
	}
	void notifyVisible() {
		const bool shown = visible();
		if (std::exchange(m_Shown, shown) == shown) return;
		if (auto fn = shown ? m_Hooks.show : m_Hooks.hide) fn();
	}
	void updateWindow() {
		if (m_CloseRequested) return;
		// 常规完成走消息队列。只有投递时队列已满才需要后续轮次重试。
		// 轮询函数可重新登记监听器。固定本轮上限，不跨回调保留容器迭代器。
		for (std::size_t i = 0, count = m_FileWatchers.size(); i < count; ++i) {
			if (auto retry = m_FileWatchers[i].lock(); retry && *retry) (*retry)();
			if (m_CloseRequested) return;
		}
		std::erase_if(m_FileWatchers, [](const auto& watcher) { return watcher.expired(); });
		syncTabs();
		if (m_Dock) {
			if (visible() && m_Bounds.w > 0 && m_Bounds.h > 0 && ((m_ContinuousRendering && wg2::backend::Now() >= m_NextUpdate) || (hasIdleWork() && wg2::backend::Now() >= m_IdleNext)))
				host()->m_NeedsRedraw = true;
			return;
		}
		if (!m_Handle) return;
		if (std::exchange(m_Events->dirty, false)) wake();
		if (std::exchange(m_Events->displayChanged, false)) m_LimitDirty = true;
		if (m_Events->inputAt) {
			if (!m_InputAt) {
				m_InputAt = m_Events->inputAt;
				m_DispatchAt = m_Events->dispatchAt;
			}
			m_Events->inputAt = 0;
		}
		if (!visible() || minimized()) m_InputAt = 0;
		// 一次轮询可能完成多次拖放。回调可注销、替换自身或关闭窗口。
		for (auto& batch : std::exchange(m_Events->drops, {})) {
			if (auto fn = m_DropFn) (*fn)(std::move(batch));
			if (m_CloseRequested) return;
		}
		const float scale = mkui_native::platformCalls.scale(m_Handle);
		if (scale > 0) {
			if (scale != m_ContentScale && scale != m_PendingScale) { m_LimitDirty = true; wake(); }
			m_PendingScale = scale == m_ContentScale ? 0.f : scale;
		}
		int pw{}, ph{};
		platform::pixels(m_Handle, &pw, &ph);
		if (mkui_native::pollRenderer(m_Renderer, visible() && !minimized(), pw, ph)) wake();
		if (mkui_native::rendererFailed(m_Renderer)) beginClose();
		if (m_CloseRequested) return;
		int w{}, h{};
		platform::size(m_Handle, &w, &h);
		if (!m_CloseRequested && (w != m_Width || h != m_Height)) {
			m_Width = w;
			m_Height = h;
			if (m_Hooks.resize) m_Hooks.resize(w, h);
		}
	}

	// 安全点执行清理。异步渲染尚未释放时保留原生窗口，下一轮再收尾。
	bool close() {
		if (m_Released) return true;
		if (!discardCandidate()) return false;
		if (m_Retiring && !m_Retiring->close()) return false;
		m_Retiring.reset();
		if (m_Destroying || m_InFrame || m_Deciding) return false;
		beginClose();
		m_Destroying = true;
		for (auto& child : m_Children) {
			if (child && !child->finishClose()) { m_Destroying = false; return false; }
		}
		m_Children.clear();
		if (host()->m_ImGuiContext) ImGui::SetCurrentContext(host()->m_ImGuiContext);
		mkui_native::DomainScope domain(m_Logical);
		if (auto fn = std::exchange(m_Hooks.closing, {})) {
			try { fn(); } catch (...) { std::cerr << "[mkui] onClosing failed\n"; }
		}
		m_Layout.clear();
		if (auto cleanup = std::exchange(m_Hooks.unmount, {})) cleanup();
		if (m_Logical) mkui_native::releaseTextures(m_Logical);
		m_FrameFns.clear();
		m_FileWatchers.clear();
		m_Shortcuts.clear();
		m_DropFn = {};
		m_FontLoader = {};
		platform::activate(m_Handle);
		if(m_ImGuiContext) {
			ImGui::SetCurrentContext(m_ImGuiContext);

			// 窗口级资源回收：默认纹理与
			// 等宽字体 provider（可能捕获了本窗口/主窗口对象，销毁上下文前按 context 清掉）
			wg2::releaseDefaultTexture(m_ImGuiContext);
			wg2::clearMonoFontProvider(m_ImGuiContext);

			if (m_Renderer && !mkui_native::releaseRenderer(m_Renderer, !wg2::detail::runningUiLoop)) {
				m_Destroying = false;
				return false;
			}
			m_Renderer = nullptr;
			const auto destroy = m_StatsOn ? wg2::backend::Now() : 0;
			mkui_native::detachSDL(m_Handle);
			mkui_native::collectTextures(true);
			wg2::detail::forgetGenerations();
			ImGui::DestroyContext(m_ImGuiContext);
			platform::destroy(m_Handle);
			if (destroy) mkui_native::frameStat(stderr, "[mkui] destroy-window=%.3fms at=%.6f\n", (wg2::backend::Now() - destroy) * 1000, destroy);
			m_Handle = nullptr;
			m_ImGuiContext = nullptr;
		}
		else if (m_Handle) {
			platform::destroy(m_Handle);
			m_Handle = nullptr;
		}
		if (m_Acquired) wg2::backend::ReleaseWindowBackend();
#ifdef _WIN32
		if(m_TimerAcquired) {
			TimerResolution::release();
			m_TimerAcquired = false;
		}
#endif
		m_Released = true;
		auto released = std::move(m_Hooks.released);
		m_Hooks = {};
		if (released) released();
		return true;
	}

	float effectiveFontSize() {
		auto* native = host();
		if (!native->m_Handle) return 0.f;
		if (!m_Dock || (!m_Logical->fontSize_ && !native->m_Logical->fontSize_))
			return native->m_TargetFontSize;
		return m_Logical->theme().fontSize;
	}

	void drawChild(const wg2::Rect& rect) {
		m_Bounds = rect;
		if (m_CloseRequested || rect.w <= 0 || rect.h <= 0 || !m_Wanted) return;
		// 嵌套窗口也直接取主窗默认值，不能把外层窗口的局部覆盖传给下一层。
		m_Theme = m_Logical->theme().withFontSize(effectiveFontSize());
		const auto& outer = parent()->m_Theme;
		struct StyleGuard {
			bool theme, font;
			~StyleGuard() {
				if (font) ImGui::PopFont();
				if (theme) wg2::detail::popTheme();
			}
		} guard{m_Theme != outer, m_Theme.fontSize != outer.fontSize};
		if (guard.theme) wg2::detail::pushTheme(m_Theme);
		if (guard.font) ImGui::PushFont(nullptr, m_Theme.fontSize / ImGui::GetStyle().FontScaleMain);
		const auto origin = ImGui::GetWindowPos();
		m_Bounds.x += origin.x;
		m_Bounds.y += origin.y;
		ImGui::SetCursorPos({rect.x, rect.y});
		ImGui::PushID(this);
		const auto flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
			(host()->m_Events->blocked ? ImGuiWindowFlags_NoInputs : 0);
		if (ImGui::BeginChild("##embedded", {rect.w, rect.h}, ImGuiChildFlags_None, flags)) {
			if (m_Width != int(rect.w) || m_Height != int(rect.h)) {
				m_Width = int(rect.w);
				m_Height = int(rect.h);
				if (auto fn = m_Hooks.resize) fn(m_Width, m_Height);
			}
			++m_FrameIndex;
			m_NeedsRedraw = false;
			drawContent({0, 0, rect.w, rect.h});
		}
		ImGui::EndChild();
		ImGui::PopID();
	}

	struct Central {
		wg2::ChromeSlot chromeSlot;
		State* active{};
		wg2::DockSpace* group{};
		wg2::Size hint(const wg2::Size&) const { return {}; }
		wg2::Policy policy() const { return {wg2::Policy::Expanding, wg2::Policy::Expanding}; }
		void draw(const wg2::Rect& r) { if (group) group->draw(r); else active->drawChild(r); }
	} m_Central;

	bool isTab() const {
		return m_Dock && m_Dock->edge == Embedded::Edge::Fill && m_Wanted && !shouldClose();
	}

	static void addTab(wg2::DockSpace& group, const std::shared_ptr<Impl>& child) {
		std::weak_ptr<Impl> weak = child;
		auto& c = *child->m_State;
		int index = group.addPanel(c.m_Title, [weak](const wg2::Rect& rect) {
			if (auto p = weak.lock()) {
				auto& tab = *p->m_State;
				if (!tab.m_Active && tab.parent()) tab.parent()->updateActiveTabs();
				tab.drawChild(rect);
			}
		});
		group.configurePanel(index, c.m_Key,
			[weak] { if (auto p = weak.lock()) p->requestClose(); },
			[weak] { if (auto p = weak.lock()) p->transition(Floating().center()); });
	}

	void syncTabs() {
		if (!std::exchange(m_TabsDirty, false)) return;
		for (std::size_t i = m_Tabs.size(); i-- > 0;) {
			if (std::ranges::any_of(m_Children, [&](auto& c) {
				return c->m_State->isTab() && c->m_State->m_Logical->id() == m_Tabs[i];
			})) continue;
			m_Group.removePanel(m_Group.panelIdAt(int(i)));
			m_Tabs.erase(m_Tabs.begin() + i);
		}
		for (auto& child : m_Children) {
			auto& c = *child->m_State;
			if (!c.isTab()) continue;
			auto id = c.m_Logical->id();
			auto it = std::ranges::find(m_Tabs, id);
			int index = int(it - m_Tabs.begin());
			if (it == m_Tabs.end()) {
				addTab(m_Group, child);
				m_Tabs.push_back(id);
			} else m_Group.renamePanel(m_Group.panelIdAt(index), c.m_Title, c.m_Key);
			if (m_Selected == id) m_Group.selectPanel(m_Group.panelIdAt(index));
		}
		m_Selected = {};
		updateActiveTabs();
	}

	// 在分发显示/隐藏通知前确定有效页签，避免首帧短暂显示后台页。
	void updateActiveTabs() {
		for (const auto& child : m_Children) {
			auto& c = *child->m_State;
			if (!c.isTab()) continue;
			const auto it = std::ranges::find(m_Tabs, c.m_Logical->id());
			if (it == m_Tabs.end()) continue;
			const bool selected = m_Group.activePanel(m_Group.panelIdAt(int(it - m_Tabs.begin())));
			if (std::exchange(c.m_Active, selected) && !selected) {
				c.releaseInput();
				c.hideModals();
			}
		}
	}

	void drawContent(wg2::Rect rect) {
		// 内嵌窗口也隔离诊断域。订阅令牌失效后不保留帧数据。
		std::erase_if(m_LayoutObservers, [](const auto& observer) { return observer.expired(); });
		if (m_LayoutObservers.empty()) {
			wg2::detail::TraceScope scope(nullptr);
			drawContentBody(rect);
			return;
		}
		const auto subscribers = m_LayoutObservers;
		wg2::detail::LayoutTrace trace;
		trace.frame.window = m_Logical->id();
		trace.frame.frame = ImGui::GetFrameCount();
		{
			wg2::detail::TraceScope scope(&trace);
			drawContentBody(rect);
		}
		trace.finish(std::ranges::any_of(subscribers, [](const auto& weak) {
			auto sub = weak.lock();
			return sub && sub->outline;
		}));
		for (const auto& weak : subscribers)
			if (auto sub = weak.lock()) sub->callback(trace.frame);
	}

	void drawContentBody(wg2::Rect rect) {
		mkui_native::DomainScope domain(m_Logical);
		const auto now = wg2::backend::Now();
		if (!m_Dock || now >= m_NextUpdate) {
			m_NextUpdate = now + frameLimitSeconds();
			m_IdleNext = std::max(m_NextUpdate, now + kIdleTickSeconds);
			for (std::size_t i = 0, n = m_FrameFns.size(); i < n && !m_CloseRequested; ++i) m_FrameFns[i]();
		}
		if (m_CloseRequested) return;
		if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) host()->m_Focused = m_Logical->m_Impl;
		// 仅消费本轮布局开始前已入队的变更。绘制回调的新变更留到下一轮。
		m_Logical->beginLayout();
		wg2::detail::LayoutScope layoutScope;
		using Edge = Embedded::Edge;
		// 子窗绘制期间允许增删。复用快照容量，只把引用保留到本次布局结束。
		auto& children = m_FrameChildren;
		children = m_Children;
		struct ReleaseChildren {
			decltype(m_FrameChildren)& snapshot;
			~ReleaseChildren() { snapshot.clear(); }
		} release{children};
		const auto saved = ImGui::GetCursorPos();
		const auto pad = m_Layout.padding();
		rect.x += pad.left; rect.y += pad.top;
		rect.w = std::max(0.f, rect.w - pad.left - pad.right);
		rect.h = std::max(0.f, rect.h - pad.top - pad.bottom);
		const auto minimum = children.empty() ? wg2::Size{} : m_Layout.minimumSize();
		wg2::detail::EdgeBudget widths(std::max(1.f, minimum.w)), heights(std::max(1.f, minimum.h));
		for (const auto& child : children) {
			const auto& c = *child->m_State;
			if (!c.m_Dock || c.m_Dock->edge == Edge::Fill || !c.m_Wanted || c.m_CloseRequested) continue;
			const auto edge = c.m_Dock->edge;
			(edge == Edge::Top || edge == Edge::Bottom ? heights : widths).include(*c.m_Dock);
		}
		for (auto edge : {Edge::Top, Edge::Bottom, Edge::Left, Edge::Right}) {
			for (auto& child : children) {
				auto& c = *child->m_State;
				if (!c.m_Dock || c.m_Dock->edge != edge || !c.m_Wanted || c.m_CloseRequested) continue;
				const bool vertical = edge == Edge::Top || edge == Edge::Bottom;
				const auto allocation = (vertical ? heights : widths).take(*c.m_Dock, vertical ? rect.h : rect.w);
				auto visibleDock = *c.m_Dock;
				visibleDock.extent = allocation.extent;
				const auto [panel, bar] = wg2::detail::takeEdge(rect, visibleDock);
				c.drawChild(panel);
				if (bar.w <= 0 || bar.h <= 0) continue;
				ImGui::SetCursorPos({bar.x, bar.y});
				ImGui::PushID(&c);
				ImGui::InvisibleButton("##divider", {bar.w, bar.h});
				if (ImGui::IsItemHovered() || ImGui::IsItemActive())
					ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
				if (ImGui::IsItemActive()) {
					const auto mouse = ImGui::GetIO().MouseDelta;
					const float delta = vertical ? mouse.y : mouse.x;
					const float sign = edge == Edge::Right || edge == Edge::Bottom ? -1.f : 1.f;
					if (delta != 0) {
						c.m_Dock->extent = std::clamp(allocation.extent + sign * delta, c.m_Dock->minExtent, allocation.maximum);
						wake();
					}
				}
				ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
					ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_SeparatorActive : ImGuiCol_Separator));
				ImGui::PopID();
			}
		}
		syncTabs();
		m_Central.active = nullptr;
		m_Central.group = m_Tabs.size() > 1 ? &m_Group : nullptr;
		for (auto& child : children) {
			auto& c = *child->m_State;
			if (c.isTab() && c.m_Active) m_Central.active = &c;
		}
		const auto groupVersion = m_Group.chromeSlot.chrome.version;
		ImGui::SetCursorPos(saved);
		rect.x -= pad.left; rect.y -= pad.top;
		rect.w += pad.left + pad.right; rect.h += pad.top + pad.bottom;
		if (!m_CloseRequested) m_Layout.draw(rect, m_Central.active ?
			wg2::BorrowedWidget::of(m_Central) : wg2::BorrowedWidget{});
		if (m_Central.group && m_Group.chromeSlot.chrome.version != groupVersion) updateActiveTabs();
	}

	// ============ 渲染一帧 ============

	void render() {
		if(!m_Handle || m_CloseRequested || m_InFrame) return;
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
			const double now = wg2::backend::Now();
			if(now < m_IdleNext) { ++m_StatSkips; return; }
			m_IdleNext = now + kIdleTickSeconds;
		}
		m_NeedsRedraw = false;
		struct FrameGuard { bool& flag; ~FrameGuard() { flag = false; } } guard{m_InFrame};
		m_InFrame = true;
		wg2::consumeFrameRequests();   // 清掉上一帧遗留的续帧请求

		platform::activate(m_Handle);
		ImGui::SetCurrentContext(m_ImGuiContext);

		// 最小化守卫：帧缓冲 0 尺寸时跳过整帧（0 尺寸布局会破坏 ImGui 窗口/ID 栈）
		int fbw0 = 0, fbh0 = 0;
		platform::pixels(m_Handle, &fbw0, &fbh0);
		if(fbw0 <= 0 || fbh0 <= 0) {
			if(redraw) m_NeedsRedraw = true;   // 尺寸暂不可用：下一轮再试
			return;
		}
		processAdaptiveScaling();   // A/B/C 字号自适应（样式改动须在 NewFrame 前）

		if (redraw) ++m_FrameIndex;

		const auto tBuild0 = std::chrono::steady_clock::now();
		mkui_native::collectTextures();
		if (std::exchange(m_Events->resetInput, false)) {
			ImGui::GetIO().ClearInputKeys();
			ImGui::GetIO().ClearInputMouse();
			ImGui::ClearActiveID();
		}
		mkui_native::newSDLFrame(m_Handle);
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

		if (m_Events->blocked) window_flags |= ImGuiWindowFlags_NoInputs;
		ImGui::Begin("MainFullWindow", nullptr, window_flags);
		const auto pos = ImGui::GetCursorPos();
		const auto avail = ImGui::GetContentRegionAvail();
		// 已完成帧记录逻辑焦点。本帧先分发快捷键，布局与绘制可立即观察模型变更。
		const auto focused = m_Focused.lock();
		m_Focused.reset();
		auto* origin = focused ? focused->m_State.get() : this;
		if (!origin->visible() || origin->host() != this) origin = this;
		const auto& io = ImGui::GetIO();
		if (!m_Events->blocked && !io.WantTextInput && SDL_GetKeyboardFocus() == m_Handle) {
			std::unordered_set<int> handled;
			for (auto* target = origin; target && target->visible(); target = target->parent()) {
				mkui_native::DomainScope domain(target->m_Logical);
				for (std::size_t i = 0, n = target->m_Shortcuts.size(); i < n && target->visible(); ++i) {
					const auto& sc = target->m_Shortcuts[i];
					const int key = wg2::backend::KeyNativeCode(sc.key);
					if (sc.ctrl == io.KeyCtrl && sc.shift == io.KeyShift && sc.alt == io.KeyAlt &&
						ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false) && handled.emplace(key).second) {
						auto callback = sc.fn;
						if (!target->acceptsInput()) break;
						CurrentContextGuard current(target->host()->m_ImGuiContext);
						callback();
						target->wake();
					}
				}
				if (target == this && !target->parent()) break;
			}
		}
		if (visible()) drawContent({pos.x, pos.y, std::max(0.f, avail.x), std::max(0.f, avail.y)});
		ImGui::End();

		// 诊断：处理鼠标点击的那一帧，打印本帧真实 hover 状态（MKUI_FRAME_STATS=1）
		if(m_StatsOn && redraw) {
			ImGuiIO& dio = ImGui::GetIO();
			if(dio.MouseClicked[0] || dio.MouseReleased[0]) {
				mkui_native::frameStat(stdout, "[mkui][%s] click-frame pos=%.0f,%.0f down=%d clicked=%d released=%d anyHovered=%d captureMouse=%d\n",
					m_Title.c_str(), dio.MousePos.x, dio.MousePos.y,
					dio.MouseDown[0] ? 1 : 0, dio.MouseClicked[0] ? 1 : 0,
					dio.MouseReleased[0] ? 1 : 0, ImGui::IsAnyItemHovered() ? 1 : 0,
					dio.WantCaptureMouse ? 1 : 0);
			}
		}

		ImGui::Render();
		const double buildMs = elapsedMs(tBuild0);
		if(!redraw || !visible()) {
			// 逻辑 tick：不提交、不 swap；但控件在 draw 里请求的续帧照样生效
			(void)wg2::detail::takeTextMeasureMisses();   // tick 的度量不计入帧统计
			if(wg2::consumeFrameRequests() > 0) m_NeedsRedraw = true;
			return;
		}

		const auto tSubmit0 = std::chrono::steady_clock::now();
		m_RetryAt = 0;
		if (!mkui_native::submitFrame(m_Renderer, fbw0, fbh0, m_Vsync, m_InputAt, m_DispatchAt,
			std::chrono::duration<double>(tBuild0.time_since_epoch()).count())) {
			m_NeedsRedraw = true;
			m_RetryAt = wg2::backend::Now() + 0.002;
		}
		if (mkui_native::rendererFailed(m_Renderer)) beginClose();
		const auto submitMs = elapsedMs(tSubmit0);

		// 动画自续帧：控件在 draw 里 requestFrame() → 下一帧继续渲染
		if(wg2::consumeFrameRequests() > 0) m_NeedsRedraw = true;

		const ImDrawData* dd = ImGui::GetDrawData();
		accumulateStats(buildMs, submitMs, dd ? static_cast<long long>(dd->TotalVtxCount) : 0);
		m_InputAt = 0;
	}

	// 无句柄（已关闭）或收到关闭请求都视为应移出引擎
	bool shouldClose() const {
		return m_CloseRequested || m_Released || (!m_Handle && !m_Dock);
	}

	// 窗口可见性 / 最小化状态（SDL 属性）：引擎据此判断本轮是否有新帧可产生
	bool visible() const {
		if (!m_Wanted || m_CloseRequested) return false;
		if (m_Dock) return m_Active && parent() && parent()->visible();
		return m_Handle && !(SDL_GetWindowFlags(m_Handle) & SDL_WINDOW_HIDDEN);
	}
	bool minimized() const {
		if (m_Dock && parent()) return parent()->minimized();
		int w{}, h{};
		if (m_Handle) platform::pixels(m_Handle, &w, &h);
		if (!w || !h) return true;
		return SDL_GetWindowFlags(m_Handle) & SDL_WINDOW_MINIMIZED;
	}

};

// ============================================================================
// window::Impl —— 构造/析构 + 建窗
// ============================================================================

window::Impl::Impl() : m_State(std::make_unique<State>()) {}
window::Impl::~Impl() {
	if (m_State) m_State->close();
}

void window::Impl::create(window& w, std::string_view title, const std::shared_ptr<Impl>& parent,
		ChildPlacement placement) {
	auto& s = *m_State;
	s.m_Logical = &w;
	s.m_Parent = parent;
	s.m_Posts = std::make_shared<wg2::detail::UiQueue>(wg2::backend::PostEmptyEvent, 4096, w.id());
	s.m_Layout.setOwner(w, w.id());
	if (auto* embedded = std::get_if<Embedded>(&placement)) {
		s.m_Dock = *embedded;
		s.m_Title = title;
		parent->activateContext();
	} else {
		const auto options = std::get<Floating>(placement);
		s.m_Limits.requested = options.minimum;
		s.create(s, title, options.width, options.height);
		s.m_Modal = options.modalWindow;
		if (s.m_Handle && options.centered && parent) s.centerOnParent();
		if (s.m_Handle && parent) s.m_Events->blocked = !s.acceptsInput();
	}
}

const void* window::Impl::setDomain(const void* owner) {
	return std::exchange(mkui_native::textureDomain, owner);
}

void window::Impl::commit() { m_State->m_Layout.commit(); }
WindowHooks& window::Impl::hooks() { return m_State->m_Hooks; }
CloseAction window::Impl::decide() { return m_State->decide(); }
void window::Impl::beginClose() { m_State->beginClose(); }
bool window::Impl::embedded() const { return m_State->m_Dock.has_value(); }
bool window::Impl::renderable() const { return !embedded() && visible() && !minimized(); }
void window::Impl::setTitle(std::string title) {
	m_State->m_Title = std::move(title);
	if (m_State->parent()) m_State->parent()->m_TabsDirty = true;
	if (auto* h = m_State->m_Handle) SDL_SetWindowTitle(h, m_State->m_Title.c_str());
	wake();
}
std::vector<WindowId> window::Impl::childrenIds() const {
	std::vector<WindowId> ids;
	for (auto& child : m_State->m_Children)
		if (!child->shouldClose()) ids.push_back(child->m_State->m_Logical->id());
	return ids;
}
void window::Impl::visit(const std::function<void(NodeView)>& fn) { m_State->m_Layout.visit(fn); }

void window::Impl::setLayoutKey(std::string key) {
	if (key.empty()) throw std::invalid_argument("MKUI: empty window key");
	m_State->m_Key = std::move(key);
	if (auto* p = m_State->parent()) p->m_TabsDirty = true;
}

std::string window::Impl::saveWorkspace() {
	if (m_State->parent()) throw std::logic_error("MKUI: save the workspace at its root");
	std::unordered_set<std::string> keys;
	std::ostringstream out;
	out << std::setprecision(std::numeric_limits<float>::max_digits10);
	auto write = [&](auto& self, Impl& item) -> void {
		auto& s = *item.m_State;
		if (item.shouldClose()) return;
		if (s.m_Key.empty() || !keys.emplace(s.m_Key).second)
			throw std::invalid_argument("MKUI: missing or duplicate window key");
		auto l = item.layoutState();
		s.syncTabs();
		const char* display = s.m_Handle ? SDL_GetDisplayName(SDL_GetDisplayForWindow(s.m_Handle)) : nullptr;
		out << std::quoted(s.m_Key) << ' ' << std::quoted(s.parent() ? s.parent()->m_Key : std::string{})
			<< ' ' << (s.m_Dock ? int(s.m_Dock->edge) : -1) << ' ' << (s.m_Dock ? s.m_Dock->extent : 0)
			<< ' ' << (s.m_Dock ? s.m_Dock->minExtent : 0) << ' ' << (s.m_Dock ? s.m_Dock->maxExtent : 0)
			<< ' ' << s.m_Wanted << ' ' << s.m_Modal << ' ' << l.x << ' ' << l.y << ' '
			<< l.width << ' ' << l.height << ' ' << l.maximized << ' ' << std::quoted(display ? display : "")
			<< ' ' << std::quoted(s.m_Group.serialize()) << '\n';
		for (const auto& child : s.m_Children) self(self, *child);
	};
	write(write, *this);
	return std::format("MKUI_WORKSPACE 2 {}\n", keys.size()) + out.str();
}

bool window::Impl::restoreWorkspace(const std::string& text, bool defer) {
	auto reject = [](std::string_view reason) {
		std::cerr << "[mkui] workspace rejected: " << reason << '\n';
		return false;
	};
	if (m_State->parent() || shouldClose()) return reject("invalid root");
	struct Entry {
		Impl* item{};
		std::optional<Embedded> dock;
		WindowLayout rect;
		std::string display, layout;
		bool shown{}, modal{}, parsed{}, effective{}, active = true;
		wg2::DockSpace group;
		std::vector<WindowId> tabs;
		std::unique_ptr<State> host;
		ImGuiContext* destination{};
	};
	// 以现有树的父先子后顺序提交。逐个校验父键，禁止换父或构造环。
	std::unordered_map<std::string, Entry> entries;
	std::vector<Entry*> order;
	auto index = [&](auto& self, Impl& item) -> bool {
		auto& s = *item.m_State;
		if (s.m_Key.empty() || item.shouldClose() || entries.contains(s.m_Key)) return false;
		auto& entry = entries[s.m_Key];
		entry.item = &item;
		order.push_back(&entry);
		for (auto& child : s.m_Children)
			if (!child->shouldClose() && !self(self, *child)) return false;
		return true;
	};
	if (!index(index, *this)) return reject("missing or duplicate window key");
	std::istringstream in(text);
	std::string tag;
	int version{};
	std::size_t count{};
	if (!(in >> tag >> version >> count) || tag != "MKUI_WORKSPACE" || version != 2 || count != order.size())
		return reject("version or window count");
	for (std::size_t i = 0; i < count; ++i) {
		std::string key, parent;
		int edge{};
		float extent{}, low{}, high{};
		if (!(in >> std::quoted(key) >> std::quoted(parent) >> edge >> extent >> low >> high) || !entries.contains(key))
			return reject("unknown window key");
		auto& e = entries.at(key);
		auto& l = e.rect;
		auto* p = e.item->m_State->parent();
		if (e.parsed || (p ? p->m_Key != parent : !parent.empty())) return reject("duplicate key or wrong parent");
		e.parsed = true;
		if (!(in >> e.shown >> e.modal >> l.x >> l.y >> l.width >> l.height >> l.maximized
			>> std::quoted(e.display) >> std::quoted(e.layout))) return reject("incomplete record");
		if (edge == -1) {
			if (extent != 0 || low != 0 || high != 0 || (!p && e.modal) || !l.valid()) return reject("invalid floating rectangle or modality");
		} else {
			if (!p || e.modal || edge < 0 || edge > int(Embedded::Edge::Fill) || l.x || l.y || l.width
				|| l.height || l.maximized || !e.display.empty()) return reject("invalid embedded window");
			e.dock = Embedded{Embedded::Edge(edge), extent, low, high};
			if (!e.dock->valid()) return reject("invalid edge size");
		}
	}
	if (!(in >> std::ws).eof()) return reject("trailing data");
	for (auto* e : order) {
		auto& s = *e->item->m_State;
		// 按候选布局自顶向下求有效可见性。未选中的页签和隐藏的内嵌祖先不能拥有活动模态窗。
		auto* parent = s.parent() ? &entries.at(s.parent()->m_Key) : nullptr;
		if (s.m_Modal && s.m_Wanted && e->dock) return reject("cannot dock an active modal");
		if (e->modal && e->shown && (!parent || !parent->effective)) return reject("hidden modal parent");
		if (e->shown && e->dock && e->dock->edge == Embedded::Edge::Fill) {
			auto it = std::ranges::find(parent->tabs, s.m_Logical->id());
			if (it == parent->tabs.end()) return reject("missing tab in parent");
			e->active = parent->group.activePanel(parent->group.panelIdAt(int(it - parent->tabs.begin())));
		}
		e->effective = e->shown && (!e->dock || (e->active && parent->effective));
		for (const auto& child : s.m_Children) {
			if (child->shouldClose()) continue;
			auto& tab = entries.at(child->m_State->m_Key);
			if (!tab.shown || !tab.dock || tab.dock->edge != Embedded::Edge::Fill) continue;
			State::addTab(e->group, child);
			e->tabs.push_back(child->m_State->m_Logical->id());
		}
		if (!e->group.deserialize(e->layout, true)) return reject("invalid tab or split tree");
	}
	if (defer) {
		m_State->m_Restore = text;
		wake();
		return true;
	}
	CurrentContextGuard context(ImGui::GetCurrentContext());
	for (auto* e : order) {
		auto& s = *e->item->m_State;
		if (s.m_Retiring && !s.m_Retiring->close()) {
			m_State->m_Restore = text;
			wake();
			return true;
		}
		s.m_Retiring.reset();
	}
	// 先创建所有不可见的新宿主并复制资源，任一步失败都保持原窗口树可用。
	try {
		bool ready = true;
		for (auto* e : order) {
			auto& s = *e->item->m_State;
			if (!e->dock && s.m_Dock) ready &= s.prepareHost(e->rect.width, e->rect.height);
			else ready &= s.discardCandidate();
		}
		if (!ready) {
			m_State->m_Restore = text;
			return true;
		}
		mkui_native::TextureTransfer textures;
		for (auto* e : order) {
			auto& s = *e->item->m_State;
			if (e->dock.has_value() != s.m_Dock.has_value()) {
				e->host = e->dock ? std::make_unique<State>() : std::move(s.m_Preparing);
			}
			e->destination = e->dock ? entries.at(s.parent()->m_Key).destination :
				(e->host ? e->host->m_ImGuiContext : s.m_ImGuiContext);
			textures.stage(s.m_Logical, e->destination);
		}
		textures.commit();
		for (auto* e : order) {
			auto& s = *e->item->m_State;
			if (s.host()->m_ImGuiContext != e->destination) s.m_Layout.hostChanged();
		}
	} catch (const std::exception& ex) {
		for (auto* e : order) {
			auto& s = *e->item->m_State;
			s.discardCandidate();
			if (e->host && !e->host->close()) s.m_Retiring = std::move(e->host);
		}
		return reject(ex.what());
	}
	for (auto* e : order) {
		auto& s = *e->item->m_State;
		s.m_Pending.reset();
		if (e->host) {
			if (s.m_Handle) {
				mkui_native::pollRenderer(s.m_Renderer, false, 0, 0);
				platform::hide(s.m_Handle);
			}
			s.swapHost(*e->host);
			if (e->dock) s.m_Retiring = std::move(e->host);
			s.parent()->host()->m_GlyphsDirty = true;
			mkui_native::invalidateFrames(s.parent()->host()->m_Renderer);
			s.m_Wanted = false;
		}
		if (s.m_Modal != e->modal && s.m_Wanted) s.setVisible(false);
		s.m_Dock = e->dock;
		s.m_Modal = e->modal;
		if (s.m_Active && !e->active) s.releaseInput();
		s.m_Active = e->active;
		s.m_Group.swapLayout(e->group);
		s.m_Tabs.swap(e->tabs);
		if (!e->dock) {
			e->item->restoreLayout(e->rect, e->display);
		}
		s.setVisible(e->shown);
		s.wake();
	}
	for (auto* e : order) {
		auto& s = *e->item->m_State;
		s.m_TabsDirty = false;
		s.m_Selected = {};
	}
	m_State->refreshInput();
	return true;
}

void window::Impl::transition(ChildPlacement placement) {
	auto& s = *m_State;
	if (!s.parent() || shouldClose() || (s.m_Modal && s.m_Wanted)) return;
	if (!std::visit([](auto p) { return p.valid(); }, placement))
		throw std::invalid_argument("MKUI: invalid child placement");
	s.m_Pending = placement;
	s.parent()->wake();
}

void window::Impl::applyTransition() {
	auto& s = *m_State;
	if (shouldClose()) return;
	if (s.m_Retiring) {
		if (!s.m_Retiring->close()) return;
		s.m_Retiring.reset();
	}
	if (!s.m_Restore.empty()) restoreWorkspace(std::exchange(s.m_Restore, {}), false);
	if (!s.root()->m_Restore.empty()) return;
	CurrentContextGuard current(ImGui::GetCurrentContext());
	if (!s.m_Pending || !s.parent() || s.parent()->shouldClose()) {
		s.discardCandidate();
		return;
	}
	const auto target = *s.m_Pending;
	const char* phase = "preflight";
	try {
		if (auto* dock = std::get_if<Embedded>(&target)) {
			if (!s.discardCandidate()) return;
			s.m_Pending.reset();
			if (s.m_Modal && s.m_Wanted) return;
			if (s.m_Handle) {
				phase = "migrate textures";
				auto retired = std::make_unique<State>();
				s.migrateTextures(s.parent()->host()->m_ImGuiContext);
				s.hostChanged();
				mkui_native::pollRenderer(s.m_Renderer, false, 0, 0);
				const auto hidden = s.m_StatsOn ? wg2::backend::Now() : 0;
				platform::hide(s.m_Handle);
				if (hidden) mkui_native::frameStat(stderr, "[mkui] dock hide=%.3fms at=%.6f\n", (wg2::backend::Now() - hidden) * 1000, hidden);
				s.swapHost(*retired);
				s.m_Retiring = std::move(retired);
			}
			s.m_Dock = *dock;
			s.m_Modal = false;
			s.m_Active = true;
			if (dock->edge == Embedded::Edge::Fill) s.parent()->m_Selected = s.m_Logical->id();
		} else {
			if (!embedded()) { s.m_Pending.reset(); return; }
			auto opt = std::get<Floating>(target);
			phase = "create hidden host";
			if (!s.prepareHost(opt.width, opt.height)) return;
			s.m_Pending.reset();
			phase = "migrate textures";
			s.migrateTextures(s.m_Preparing->m_ImGuiContext);
			s.hostChanged();
			s.swapHost(*s.m_Preparing);
			s.m_Preparing.reset();
			s.m_Dock.reset();
			s.m_Modal = opt.modalWindow;
			if (opt.centered) s.centerOnParent();
			const auto begin = s.m_StatsOn ? wg2::backend::Now() : 0;
			if (s.m_Wanted) { s.m_Wanted = false; s.setVisible(true); }
			if (begin) mkui_native::frameStat(stderr, "[mkui] float show=%.3fms at=%.6f\n", (wg2::backend::Now() - begin) * 1000, begin);
		}
		s.parent()->host()->m_GlyphsDirty = true;
		mkui_native::invalidateFrames(s.parent()->host()->m_Renderer);
		s.parent()->m_TabsDirty = true;
		s.parent()->wake();
		s.root()->refreshInput();
		s.wake();
	} catch (const std::exception& ex) {
		s.m_Pending.reset();
		s.discardCandidate();
		auto id = s.m_Logical->id();
		std::cerr << std::format("[mkui] {}:{} {} failed during {}: {}\n", id.slot, id.generation,
			std::holds_alternative<Embedded>(target) ? "dock" : "float", phase, ex.what());
	}
}

// ============================================================================
// window::Impl —— 引擎内部调度
// ============================================================================

UiPoster window::Impl::poster() const noexcept {
	return m_State->m_Posts ? m_State->m_Posts->poster() : UiPoster{};
}

void wg2::Chrome::releaseInput() noexcept {
	if (owner && item.id && (item.active || focused)) {
		CurrentContextGuard guard(static_cast<ImGuiContext*>(owner->m_Impl->context()));
		if (ImGui::GetCurrentContext() && ImGui::GetActiveID() == item.id) ImGui::ClearActiveID();
	}
	focused = false;
	item = {};
}

bool window::Impl::hasPostedTasks() const {
	return m_State->m_Posts && m_State->m_Posts->pending();
}

void window::Impl::preparePostedTasks() {
	if(shouldClose()) m_State->beginClose();
	else if(m_State->m_Posts) m_State->m_Posts->prepareBatch();
}

bool window::Impl::dispatchPostedTasks() {
	auto& posts = m_State->m_Posts;
	if (!posts || shouldClose()) return false;
	activateContext();
	mkui_native::DomainScope domain(m_State->m_Logical);
	const bool ran = posts->runOne();
	if (ran && !shouldClose()) m_State->host()->m_NeedsRedraw = true;
	return ran;
}

void window::Impl::render() {
	// 在下一帧读取像素尺寸之前应用回调内的请求，避免用旧尺寸发布一帧。
	if (auto layout = std::exchange(m_State->m_NextLayout, {})) restoreLayout(*layout);
	if (m_State->m_LimitDirty) m_State->applyClientMinimum();
	m_State->render();
}

bool window::Impl::shouldClose() const { return m_State->shouldClose(); }

void window::Impl::close() {
	m_State->beginClose();
	if (!wg2::detail::runningUiLoop && !m_State->m_InFrame) m_State->close();
}

void window::Impl::processWindowEvents() {
	if (shouldClose()) return;
	auto& s = *m_State;
	mkui_native::DomainScope domain(s.m_Logical);
	activateContext();
	if (s.m_Handle && std::exchange(s.m_Events->close, false)) s.requestClose();
	if (shouldClose()) return;
	std::erase_if(s.m_Children, [](const auto& child) { return !child->valid(); });
	s.syncTabs();
	// 先交付已发生的显隐变化，避免同一批任务中的反向操作把前一个事件覆盖。
	s.notifyVisible();
}

void window::Impl::updateWindow() {
	if (!shouldClose()) { mkui_native::DomainScope domain(m_State->m_Logical); activateContext(); m_State->updateWindow(); }
}

bool window::Impl::finishClose() { return m_State->close(); }

double window::Impl::retryDeadline() const { return m_State->m_RetryAt; }

double window::Impl::idleDeadline() const {
	return m_State->nextUpdate();
}

PresentMode window::Impl::presentMode() const {
	if (!valid()) return PresentMode::Unknown;
	const auto* host = m_State->host();
	if (!host || !host->m_Renderer) return PresentMode::Unknown;
	switch (mkui_native::effectiveMode(host->m_Renderer)) {
	case VK_PRESENT_MODE_FIFO_KHR: return PresentMode::Fifo;
	case VK_PRESENT_MODE_IMMEDIATE_KHR: return PresentMode::Immediate;
	case VK_PRESENT_MODE_MAILBOX_KHR: return PresentMode::Mailbox;
	default: return PresentMode::Unknown;
	}
}

bool window::Impl::visible() const { return m_State->visible(); }
bool window::Impl::minimized() const { return m_State->minimized(); }
bool window::Impl::needsFrame() const { return m_State->needsFrame(); }
double window::Impl::frameLimitSeconds() const { return m_State->frameLimitSeconds(); }

float window::Impl::fontSize() const { return m_State->effectiveFontSize(); }
const std::vector<wg2::Glyph>& window::Impl::glyphRanges() const { return m_State->m_GlyphRanges; }

void window::Impl::requestRescale(float fontSize) { m_State->requestRescale(fontSize); }

void window::Impl::activateContext() {
	// 引擎在 PollEvents 前后兜底切上下文；无上下文时无操作
	if (auto* ctx = m_State->host()->m_ImGuiContext) ImGui::SetCurrentContext(ctx);
}

Mk::wg2::NativeContextHandle window::Impl::context() const {
	return m_State->host()->m_ImGuiContext;
}

// ============================================================================
// window::Impl —— window 成员函数使用的窄操作
// ============================================================================

bool window::Impl::valid() const { return !m_State->m_Released && (m_State->m_Handle || embedded()); }

std::uintptr_t window::Impl::nativeWindowHandle() const {
	// 原生窗口句柄（HWND）只作诊断/打印；关闭后为 0
	if (embedded() && m_State->parent()) return m_State->m_Parent.lock()->nativeWindowHandle();
	if (!m_State->m_Handle) return 0;
#ifdef _WIN32
	return reinterpret_cast<std::uintptr_t>(SDL_GetPointerProperty(
		SDL_GetWindowProperties(m_State->m_Handle), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
#else
	return reinterpret_cast<std::uintptr_t>(m_State->m_Handle);
#endif
}

unsigned long long window::Impl::frameIndex() const { return m_State->m_FrameIndex; }

// ============ 窗口级内容布局：直接子项管理（Mk::wg2::detail::WindowLayoutEngine） ============

MountHandle window::Impl::mount(const wg2::BorrowedWidget& widget, std::optional<wg2::Placement> placement, std::shared_ptr<wg2::detail::LayoutContent> content) {
	if (shouldClose()) return {};
	auto h = m_State->m_Layout.mount(widget, placement, std::move(content));
	wake();
	return h;
}
bool window::Impl::replace(MountHandle h, const wg2::BorrowedWidget& widget, std::shared_ptr<wg2::detail::LayoutContent> content) {
	if (shouldClose() || !m_State->m_Layout.replace(h, widget, std::move(content))) return false;
	wake();
	return true;
}
bool window::Impl::setPlacement(MountHandle h, const wg2::Placement& placement) {
	if (shouldClose() || !m_State->m_Layout.setPlacement(h, placement)) return false;
	wake();
	return true;
}
bool window::Impl::remove(MountHandle h) {
	if (shouldClose() || !m_State->m_Layout.remove(h)) return false;
	wake();
	return true;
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

// 绘制回调也可修改配置。只标记所属宿主，在下一帧开始时再切换样式或重装字体。
void window::Impl::refreshTheme() {
	auto* native = m_State->host();
	native->m_ThemeDirty = true;
	native->wake();
}

void window::Impl::refreshGlyphs() {
	auto* native = m_State->host();
	native->m_GlyphsDirty = true;
	native->wake();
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
	m_State->wake();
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
	m_State->wake();
}

void window::Impl::setFontFallbacks(wg2::FontRole role, std::vector<wg2::FontSource> sources) {
	auto& fallbacks = role == wg2::FontRole::Ui ? m_State->m_UiFallbacks : m_State->m_MonoFallbacks;
	fallbacks = std::move(sources);
	m_State->m_FontCacheDirty = true;
	m_State->wake();
}

// 自适应总开关（默认关，测试保持确定性）
void window::Impl::subscribeLayout(const wg2::LayoutToken& token) {
	m_State->m_LayoutObservers.push_back(token);
	m_State->wake();
}

void window::Impl::setAutoScaleFont(bool on) {
	auto& s = *m_State;
	if (s.m_ScalePolicy) {
		if (on) s.requestRescale(s.m_TargetFontSize);
		s.m_ScalePolicy.reset();
	}
	s.m_AutoScaleFont = on;
	s.wake();
}

void window::Impl::setScalePolicy(ScalePolicy policy) {
	if (!(policy.designFontSize > 0 && policy.userScale > 0)
		|| !std::isfinite(policy.designFontSize * policy.userScale))
		throw std::invalid_argument("MKUI: invalid scale policy");
	m_State->m_ScalePolicy = policy;
	m_State->m_PendingRescale = -1;
	m_State->wake();
}

std::optional<ScalePolicy> window::Impl::scalePolicy() const { return m_State->m_ScalePolicy; }

void window::Impl::setMinimumClientSize(ClientPixels value) {
	if (value.width < 0 || value.height < 0)
		throw std::invalid_argument("MKUI: negative client minimum");
	auto& s = *m_State;
	if (s.m_Dock) throw std::logic_error("MKUI: embedded panel has no native client area");
	s.m_Limits.requested = value;
	s.m_LimitDirty = true;
	if (!s.m_InFrame) s.applyClientMinimum();
	s.wake();
}

ClientSizeLimits window::Impl::clientSizeLimits() const { return m_State->m_Limits; }

// 每帧逻辑：引擎在 user UI 之前分发（布局之前执行 → 本帧几何用得到新状态）
void window::Impl::addFrameFn(std::function<void()> fn) {
	m_State->m_FrameFns.push_back(std::move(fn));
}

std::uint32_t window::Impl::dialogHost() const {
	auto* handle = m_State->host()->m_Handle;
	return handle ? SDL_GetWindowID(handle) : 0;
}

void window::Impl::addFileWatcher(std::weak_ptr<std::function<void()>> watcher) {
	m_State->m_FileWatchers.push_back(std::move(watcher));
}

// 系统文件拖入：注册回调（路径列表）；回调在 UI 线程（SDL 事件分发）里调用
void window::Impl::setDropFn(std::function<void(std::vector<std::string>)> fn) {
	m_State->m_DropFn = fn ? std::make_shared<State::DropFn>(std::move(fn)) : nullptr;
}

// 子窗口挂载到父窗口：父窗口关闭 → 子窗口跟随关闭；子窗口点 X = 隐藏（生命周期随父）。// 父窗口持有子窗口的共享引用——应用侧的窗口对象可以是局部变量
void window::Impl::addChild(std::shared_ptr<window::Impl> child) {
	if (!child || child.get() == this || shouldClose() || child->shouldClose()) return;
	for (auto parent = m_State->m_Parent.lock(); parent; parent = parent->m_State->m_Parent.lock())
		if (parent == child) throw std::invalid_argument("MKUI: cyclic window parent");
	if (auto parent = child->m_State->m_Parent.lock(); parent && parent.get() != this)
		throw std::invalid_argument("MKUI: window already has a parent");
	std::erase_if(m_State->m_Children, [](const auto& w) { return !w->valid(); });
	if (std::ranges::contains(m_State->m_Children, child)) return;
	child->m_State->m_Parent = weak_from_this();
	if (child->embedded()) m_State->host()->m_GlyphsDirty = true;
	m_State->m_Children.push_back(std::move(child));
	m_State->m_TabsDirty = true;
}

// ---- 显示 / 隐藏 / 关闭请求 ----

void window::Impl::show() {
	if (!m_State->m_Hooks.released) throw std::logic_error("MKUI: show requires a published, live window");
	m_State->setVisible(true);
}
void window::Impl::hide() { m_State->setVisible(false); }

void window::Impl::requestClose() {
	m_State->requestClose();
}

// ---- 帧率 / 垂直同步 / 连续渲染 ----

void window::Impl::setVsync(bool on) {
	m_State->m_Vsync = on;
	wake();
}

void window::Impl::setFrameLimit(float fps) {
	m_State->m_FrameLimitFps = fps > 0.0f ? fps : 0.0f;
}
float window::Impl::frameLimit() const { return m_State->m_FrameLimitFps; }

bool window::Impl::continuousRendering() const { return m_State->m_ContinuousRendering; }
void window::Impl::setContinuousRendering(bool on) { m_State->m_ContinuousRendering = on; wake(); }

// 请求下一帧（事件驱动渲染）：应用层在异步任务完成、定时器到期等「非输入引起的变化」后调用
void window::Impl::wake() { m_State->wake(); }

// ============================================================================
// window::Impl —— 窗口位置/尺寸持久化（原 window 成员函数，逻辑逐行迁移）
// ============================================================================

WindowLayout window::Impl::layoutState() const {
	WindowLayout l;
	if(!m_State->m_Handle) return l;
	platform::size(m_State->m_Handle, &l.width, &l.height);
	SDL_GetWindowPosition(m_State->m_Handle, &l.x, &l.y);
	l.maximized = SDL_GetWindowFlags(m_State->m_Handle) & SDL_WINDOW_MAXIMIZED;
	return l;
}

// 布局合法性：尺寸必须为正，且「标题栏」要落在某个显示器的工作区内、窗口主体至少露出一点。
// 坏数据（例如全 0 的 layout.txt）或换了分辨率/拔掉显示器后的越界位置都判为不可达，
// 避免窗口被恢复到屏幕外、标题栏点不到导致无法拖动。
bool window::Impl::layoutReachable(const WindowLayout& l) const {
	if (!m_State->m_Handle || !l.valid()) return false;
	int count{};
	std::unique_ptr<SDL_DisplayID, decltype(&SDL_free)> monitors(SDL_GetDisplays(&count), SDL_free);
	for (int i = 0; i < count; ++i) {
		SDL_Rect area{};
		if (SDL_GetDisplayUsableBounds(monitors.get()[i], &area) && platform::reachable(m_State->m_Handle, l, area))
			return true;
	}
	return false;
}

void window::Impl::centerOnPrimaryMonitor() {
	if (!m_State->m_Handle) return;
	const auto [x, y, w, h] = mkui_native::primaryArea();
	const SDL_Rect work{x, y, w, h};
	platform::center(m_State->m_Handle, work, work);
}

void window::Impl::restoreLayout(const WindowLayout& l, std::string_view display) {
	auto* handle = m_State->m_Handle;
	if (!handle || !l.valid()) return;
	if (m_State->m_InFrame) {
		m_State->m_NextLayout = l;
		m_State->wake();
		return;
	}
	m_State->m_NextLayout.reset();
	if (SDL_GetWindowFlags(handle) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(handle);
	const auto started = m_State->m_StatsOn ? wg2::backend::Now() : 0;
	int w{}, h{}, x{}, y{};
	m_State->applyClientMinimum();
	const auto min = m_State->m_AppliedUnits;
	const int width = std::max(min.width, l.width), height = std::max(min.height, l.height);
	if (!platform::size(handle, &w, &h) || w != width || h != height)
		platform::setSize(handle, width, height);
	if (!m_State->restoreDisplay(display, l)) {
		if (!layoutReachable(l)) centerOnPrimaryMonitor();
		else if (!SDL_GetWindowPosition(handle, &x, &y) || x != l.x || y != l.y)
			platform::setPos(handle, l.x, l.y);
	}
	if (l.maximized) platform::maximize(handle);
	if (started) mkui_native::frameStat(stderr, "[mkui] apply-size=%.3fms at=%.6f\n", (wg2::backend::Now() - started) * 1000, started);
}

// ============================================================================
// Mk::window —— 构造函数（原 window.h 的 window(...) 主体）
// ============================================================================
// 仅挂载成功的窗口才由 EngineCore 加入调度。
window::window(WindowId id, std::string_view title, window* parent, ChildPlacement placement)
	: id_(id), parent_(parent ? parent->id() : WindowId{}), root_(parent ? parent->rootId() : id),
	  m_Impl(std::make_shared<Impl>()) {
	m_Impl->create(*this, title, parent ? parent->m_Impl : nullptr, placement);
}

// ============================================================================
// Mk::workAreaSize —— 窗口默认尺寸（原 window.h 末尾的 inline 版本）
// ============================================================================
// 窗口默认尺寸 = 主显示器工作区百分比（上限 maxW×maxH）：
// 小屏不超出工作区、大屏饱满；取不到显示器信息时退回上限值
std::pair<int, int> workAreaSize(float fracW, float fracH, int maxW, int maxH) {
	const auto [wx, wy, ww, wh] = mkui_native::primaryArea();
	if(ww <= 0 || wh <= 0) return {maxW, maxH};
	return {std::min(maxW, static_cast<int>(ww * fracW)), std::min(maxH, static_cast<int>(wh * fracH))};
}

} // namespace Mk
