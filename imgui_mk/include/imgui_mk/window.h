#pragma once
#include <imgui_mk/windowRendereren.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/style.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/font.h>
#include <imgui_mk/ui/wg2/texture.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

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

namespace Mk {

	// 窗口位置/尺寸状态（持久化用；纯数据 + 文本序列化，可离线测试）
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

	// 1ms 定时器精度：Windows 默认定时器粒度约 15.6ms，glfwWaitEventsTimeout / sleep_for
	// 的等待会被拉长到下一个 tick（实测 60fps 节拍变成 22ms）。帧率上限依赖毫秒级等待，
	// 所以窗口存活期间临时提高精度，全部窗口关闭后恢复。进程内引用计数，可回滚。
#ifdef _WIN32
	struct TimerResolution {
		static int& refs() { static int n = 0; return n; }
		static void acquire() { if(refs()++ == 0) timeBeginPeriod(1); }
		static void release() { if(--refs() <= 0) { refs() = 0; timeEndPeriod(1); } }
	};
#endif

	class window {
	public:
		// 窗口实际状态（GLFW 句柄 + ImGui 上下文）。window 是共享句柄：
		// 引擎与调用方共同持有 Impl；close() 会立即销毁 GLFW 窗口与 ImGui 上下文，
		// 但 Impl 对象本身存活到最后一个 shared_ptr 释放（释放时再次 close() 为空操作）。
		struct Impl {
			struct CurrentContextGuard {
				ImGuiContext* previous;

				explicit CurrentContextGuard(ImGuiContext* context) : previous(ImGui::GetCurrentContext()) {
					ImGui::SetCurrentContext(context);
				}
				~CurrentContextGuard() { ImGui::SetCurrentContext(previous); }

				CurrentContextGuard(const CurrentContextGuard&) = delete;
				CurrentContextGuard& operator=(const CurrentContextGuard&) = delete;
			};

			GLFWwindow* m_Handle = nullptr;
			ImGuiContext* m_ImGuiContext = nullptr;
			// 每帧 UI 回调（组件注入窗口内容，如主窗口组件）

			// 中央内容挂载（Qt setCentralWidget 语义）：窗口每帧自动对其做根布局
						std::function<void(const wg2::Rect&)> m_CentralFn;   // wg2 回调挂载
		void* m_CentralRoot = nullptr;                   // 直挂控件标记（幂等判重：帧内重复挂载安全）
			float m_CentralPadX = 0.0f, m_CentralPadY = 0.0f;
			// 注册式每帧机制（引擎在 user UI 之前统一分发）
			struct Shortcut {
				ImGuiKey key;
				bool ctrl = false, shift = false, alt = false;
				std::function<void()> fn;
			};
			std::vector<Shortcut> m_Shortcuts;               // 快捷键轮询（addShortcut 注册）
			std::vector<std::function<void()>> m_FileWatchers;   // 文件对话框托管（watchFileDialog 注册，每帧 poll）
			std::vector<std::function<void()>> m_FrameFns;   // 应用每帧逻辑（onFrame 注册，user UI 之前分发）
			std::function<void(std::vector<std::string>)> m_DropFn;   // 系统文件拖入（onFilesDropped 注册）
			struct AuxFont { float scale; ImFont** out; ImFont* baked = nullptr; };   // 追加字体（装载字体集时写回 baked 与 out）
			std::vector<AuxFont> m_AuxFonts;
			std::vector<std::shared_ptr<Impl>> m_Children;  // 挂载的子窗口（mountChild；父关随关，生命周期随父）
			std::function<void()> m_OnClose;                // 关闭前回调（窗口销毁前调用一次；保存布局等用）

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
			unsigned long long m_FrameIndex = 0;   // 已渲染帧数（1 起）
			std::function<bool(float)> m_FontLoader;  // 字号 → 装入字体；空 = 默认 CJK 链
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

			~Impl() {
				close();
			}

			// TTF 字节缓存：重装字体集会重新 Add 字体，而 ImGui 的文件接口每次都重读 18MB 字体文件；
			// 缓存到内存后，重装只付解析/栅格化成本（FontDataOwnedByAtlas=false，指向常驻缓存）。
			static const std::vector<char>* cachedFontFile(const char* path) {
				static std::unordered_map<std::string, std::vector<char>> cache;
				const auto it = cache.find(path);
				if(it != cache.end()) return it->second.empty() ? nullptr : &it->second;
				std::FILE* f = std::fopen(path, "rb");
				if(!f) { cache.emplace(path, std::vector<char>{}); return nullptr; }
				std::fseek(f, 0, SEEK_END);
				const long sz = std::ftell(f);
				std::fseek(f, 0, SEEK_SET);
				std::vector<char> data;
				if(sz > 0) {
					data.resize(static_cast<std::size_t>(sz));
					if(std::fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
				}
				std::fclose(f);
				const auto [ins, _] = cache.emplace(std::string(path), std::move(data));
				return ins->second.empty() ? nullptr : &ins->second;
			}
			static ImFont* addFontFromFile(const char* path, float px, ImFontConfig* cfg, const ImWchar* ranges) {
				if(const std::vector<char>* bytes = cachedFontFile(path)) {
					ImFontConfig local = cfg ? *cfg : ImFontConfig{};
					local.FontDataOwnedByAtlas = false;
					return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
						const_cast<char*>(bytes->data()), static_cast<int>(bytes->size()), px, &local, ranges);
				}
				return ImGui::GetIO().Fonts->AddFontFromFileTTF(path, px, cfg, ranges);
			}

			// 默认字体链：按字号加载中文（雅黑→黑体→宋体）。
			// 字形 = 「常用汉字」+ 应用登记用字（setExtraGlyphs）：重建快且覆盖界面文案；
			// 需要全量 CJK（生僻字）时设 MKUI_FONT_FULL_CJK=1。
			// ImGui 默认字体仅含 ASCII，中文会渲染成“?”；全部缺失时退回默认字体
			static bool defaultFontLoader(float fontSize) {
				ImGuiIO& io = ImGui::GetIO();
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
				const ImWchar* ranges = wg2::fontGlyphRanges();
				for(const char* path : cjkFonts) {
					if(addFontFromFile(path, fontSize, &cfg, ranges)) {
						return true;
					}
				}
				return false;
			}

			// 追加字体（等宽编程字体）：优先系统常见编程字体，找不到则退回内置点阵字体。
			// 再合并「常用汉字」子集——Consolas 之类没有 CJK，代码里写中文注释时不会出现 '?'。
			static ImFont* loadMonoFont(float px) {
				ImGuiIO& io = ImGui::GetIO();
				static const char* kMonoFonts[] = {
					"C:\\Windows\\Fonts\\consola.ttf",   // Consolas（VS / Windows 终端默认）
					"C:\\Windows\\Fonts\\CascadiaMono.ttf",
					"C:\\Windows\\Fonts\\CascadiaCode.ttf",
					"C:\\Windows\\Fonts\\lucon.ttf",     // Lucida Console
					"C:\\Windows\\Fonts\\cour.ttf",      // Courier New
				};
				auto exists = [](const char* path) {
					std::FILE* f = std::fopen(path, "rb");
					if(!f) return false;
					std::fclose(f);
					return true;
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
					return io.Fonts->AddFontDefault(&cfg);
				}
				static const char* kCjkFonts[] = {
					"C:\\Windows\\Fonts\\msyh.ttc",
					"C:\\Windows\\Fonts\\simhei.ttf",
				};
				for(const char* path : kCjkFonts) {
					if(!exists(path)) continue;
					ImFontConfig merge;
					merge.MergeMode = true;
					if(addFontFromFile(path, px, &merge, wg2::fontGlyphRanges())) break;
				}
				return mono;
			}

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
				const int before = io.Fonts->Fonts.Size;
				if(m_FontLoader) m_FontLoader(px);
				else defaultFontLoader(px);
				ImFont* main = io.Fonts->Fonts.Size > before
					? io.Fonts->Fonts[before]
					: (io.Fonts->Fonts.Size > 0 ? io.Fonts->Fonts[0] : nullptr);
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
				wg2::applyTheme(m_ImGuiContext, m_Theme);   // 内部推进几何缓存代数
			}

			// 帧内自适应处理（render 顶部，上下文/GL 已切到本窗口，NewFrame 之前）：
			//   A 显式请求（rescale/setFontLoader/addAuxFont）：重设设计字号基线 / 重装字体集
			//   B 跨屏/系统 DPI：窗口尺寸按比例同步 + 字号重算（动态图集按新密度栅格化，无需重建）
			//   C 尺寸比例：比例 = min(宽/构造宽, 高/构造高)——取小者，宽而矮的窗口不会把字号放大到溢出；
			//      目标字号 = 设计字号 × 比例 × contentScale
			void processAdaptiveScaling() {
				if(m_PendingRescale > 0.0f) {
					const float px = m_PendingRescale;
					m_PendingRescale = -1.0f;
					if(m_FontCacheDirty) loadFontSet(m_FontPx > 0.0f ? m_FontPx : px);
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
					glfwSetWindowSize(m_Handle, (int)(w * k), (int)(h * k));
				}
				if(!m_AutoScaleFont) return;

				int w = 0, h = 0;
				glfwGetWindowSize(m_Handle, &w, &h);
				applyFontSize(m_BaseFontSize * sizeRatio(w, h) * m_ContentScale);
			}

			// —— 帧调度 ——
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
			static double elapsedMs(const std::chrono::steady_clock::time_point& t0) {
				return std::chrono::duration<double, std::milli>(
					std::chrono::steady_clock::now() - t0).count();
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

			// 真正关闭窗口：销毁 GLFW 窗口并清理 ImGui 后端/上下文。
			// 与 shared_ptr 引用计数无关——引擎发现窗口关闭、或调用方主动 close()，
			// 都会立即销毁窗口状态，所有共享句柄同步失效（getHandle() 返回 nullptr）。
			void close() {
				// 子窗口跟随关闭：置 shouldClose 后由引擎循环在各自迭代执行有序清理
				//（不在本窗口 close 内嵌套销毁，保持各自上下文独立的关闭顺序）
				for(auto& c : m_Children) {
					if(c && c->m_Handle) glfwSetWindowShouldClose(c->m_Handle, true);
				}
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
					wg2::applyTheme(m_ImGuiContext, m_Theme);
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
						   && ImGui::IsKeyPressed(sc.key, false)) sc.fn();
					}
				}
				for(const auto& watch : m_FileWatchers) watch();



				// 布局由窗口自动驱动（控件树与窗口交互；应用侧零布局调用）
				// 坐标约定：传给控件树的 Rect 是窗口局部坐标（与 contentRect() 一致；内容区起点 + pad 增量）
				// 空闲逻辑 tick 也重建控件树：ImGui 的悬停/点击依赖「上一帧提交过该窗口」
				// （WasActive），只跑 onFrame 不建 UI 会让 BeginChild 子窗口失活，导致点击丢失。
				if(m_CentralFn) {
					const ImVec2 p = ImGui::GetCursorPos();
					const ImVec2 avail = ImGui::GetContentRegionAvail();
					m_CentralFn(wg2::Rect{
						p.x + m_CentralPadX, p.y + m_CentralPadY,
						std::max(0.0f, avail.x - m_CentralPadX * 2.0f),
						std::max(0.0f, avail.y - m_CentralPadY * 2.0f)});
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
					wg2::detail::takeTextMeasureMisses();   // tick 的度量不计入帧统计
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

			static void MouseButtonCallback(GLFWwindow* win, int button, int action, int mods) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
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
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_ScrollCallback(win, xoffset, yoffset);
			}
			static void KeyCallback(GLFWwindow* win, int key, int scancode, int action, int mods) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_KeyCallback(win, key, scancode, action, mods);
			}
			static void CharCallback(GLFWwindow* win, unsigned int c) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_CharCallback(win, c);
			}
			static void CursorPosCallback(GLFWwindow* win, double x, double y) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();   // 鼠标移动改变悬停项：需要新帧
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_CursorPosCallback(win, x, y);
			}
			// 焦点变化：键盘导航/悬停高亮状态变化 → 需要新帧；转发给后端（io.AddFocusEvent）
			static void FocusCallback(GLFWwindow* win, int focused) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_WindowFocusCallback(win, focused);
			}
			// 光标进入/离开：悬停状态复位 → 需要新帧
			static void CursorEnterCallback(GLFWwindow* win, int entered) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				impl->wake();
				CurrentContextGuard contextGuard(impl->m_ImGuiContext);
				ImGui_ImplGlfw_CursorEnterCallback(win, entered);
			}
			// 帧缓冲尺寸变化（拖拽缩放/跨屏 DPI）：必须出新帧，否则画面尺寸停在旧帧
			static void FramebufferSizeCallback(GLFWwindow* win, int, int) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl) return;
				impl->wake();
			}
			// 系统要求重绘（窗口被遮挡后露出）：必须出新帧，否则显示陈旧内容
			static void WindowRefreshCallback(GLFWwindow* win) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl) return;
				impl->wake();
			}
			// 最小化 / 最大化 / 还原：窗口内容需要重绘（还原时没有输入事件，必须靠这里唤醒）
			static void IconifyCallback(GLFWwindow* win, int) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl) return;
				impl->wake();
			}
			static void MaximizeCallback(GLFWwindow* win, int) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl) return;
				impl->wake();
			}
			// 跨屏拖动/系统缩放变化：只记录新比例（回调线程/时机不安全，
			// 不碰 GL 与 ImGui），下一帧 render 顶部统一处理
			static void ContentScaleCallback(GLFWwindow* win, float xscale, float) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl) return;
				impl->wake();
				if(!impl->m_AutoScaleFont || xscale <= 0.0f) return;
				impl->m_PendingScale = xscale;
			}
			// 系统文件拖入：转交应用回调（路径列表）
			static void DropCallback(GLFWwindow* win, int count, const char** paths) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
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

		window(const char* title, int width, int height) : m_Impl(std::make_shared<Impl>()) {
			Impl& impl = *m_Impl;
			impl.m_Title = title ? title : "";
			impl.m_StatsOn = std::getenv("MKUI_FRAME_STATS") != nullptr;   // 帧统计：确认瓶颈在构建还是等 vsync
			impl.m_ForceRedraw = std::getenv("MKUI_FORCE_REDRAW") != nullptr;   // 基准对比：每帧全量重绘
			// 帧率上限默认 = 主显示器刷新率（取不到时 60）：保证活跃时也不会空转到几千 fps
			impl.m_FrameLimitFps = 60.0f;
			if(GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
				if(const GLFWvidmode* vm = glfwGetVideoMode(mon)) {
					if(vm->refreshRate > 0) impl.m_FrameLimitFps = static_cast<float>(vm->refreshRate);
				}
			}
			if(const char* env = std::getenv("MKUI_FRAME_LIMIT")) {   // 压测/对比：覆盖帧率上限
				const float fps = static_cast<float>(std::atof(env));
				if(fps > 0.0f) impl.m_FrameLimitFps = fps;
			}

			impl.m_Handle = Rendererengine<opengl, int>::init(title, width, height);
			// 建窗失败（GLFW/GLAD 初始化失败）：保持空句柄，跳过全部 GLFW/ImGui 初始化与引擎注册，
			// 由调用方用 valid() 判断并安全早退（MainWindow 的 run()/show() 已处理）
			if(!impl.m_Handle) return;
			glfwSetWindowUserPointer(impl.m_Handle, &impl);
			glfwMakeContextCurrent(impl.m_Handle);

			IMGUI_CHECKVERSION();
			impl.m_ImGuiContext = ImGui::CreateContext();
			ImGui::SetCurrentContext(impl.m_ImGuiContext);

			// 键盘导航（Tab/方向键/回车）与平台 IME 候选框定位
			ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
#ifdef MK_HAS_GLFW_NATIVE
			ImGui::GetPlatformIO().Platform_SetImeDataFn = &Impl::SetImeData;
#endif

			// 全局默认主题（setDefaultTheme 须在首个窗口创建前调用；此处读取默认值）
			impl.m_Theme = wg2::defaultTheme();
			const wg2::Theme& theme = impl.m_Theme;

			// 自适应状态初始化（先算 contentScale：设计字号由它归一）：
			//   设计字号 = 构造字号 / 本窗口所在显示器的 contentScale（剥离 scaledForMonitor 预乘）
			//   比例基准 = 构造时的窗口尺寸（此后按尺寸比例无级缩放，构造尺寸下比例恒为 1.0）
			{
				int w0 = 0, h0 = 0;
				glfwGetWindowSize(impl.m_Handle, &w0, &h0);
				impl.m_RefW = w0 > 0 ? static_cast<float>(w0) : 1.0f;
				impl.m_RefH = h0 > 0 ? static_cast<float>(h0) : 1.0f;
				float sx = 0.0f, sy = 0.0f;
				glfwGetWindowContentScale(impl.m_Handle, &sx, &sy);
				impl.m_ContentScale = (sx > 0.0f && sy > 0.0f) ? (sx + sy) * 0.5f : wg2::dpiScale();
			}
			// 按主题字号装入默认字体链（中文常用字形，见 defaultFontLoader）。
			// 1.92 动态图集按需栅格化：整个生命周期只装这一次，之后字号变化只改 FontScaleMain。
			impl.loadFontSet(theme.fontSize);
			impl.m_BaseFontSize = theme.fontSize / impl.m_ContentScale;
			impl.m_TargetFontSize = theme.fontSize;

			// 应用默认主题（几何随 fontSize 等比），可用 setTheme 换肤
			wg2::applyTheme(impl.m_ImGuiContext, theme);

			// 帧率上限依赖毫秒级等待：窗口存活期间提高定时器精度（全部关闭后恢复）
#ifdef _WIN32
			TimerResolution::acquire();
			impl.m_TimerAcquired = true;
#endif

			// 初始化ImGui的OpenGL3后端
			ImGui_ImplGlfw_InitForOpenGL(impl.m_Handle, true);
			ImGui_ImplOpenGL3_Init("#version 130");

			// 默认开启垂直同步（防撕裂、限制渲染帧率）；可 setVsync 运行时切换
			glfwSwapInterval(impl.m_Vsync ? 1 : 0);

			glfwSetMouseButtonCallback(impl.m_Handle, Impl::MouseButtonCallback);
			glfwSetScrollCallback(impl.m_Handle, Impl::ScrollCallback);
			glfwSetKeyCallback(impl.m_Handle, Impl::KeyCallback);
			glfwSetCharCallback(impl.m_Handle, Impl::CharCallback);
			glfwSetCursorPosCallback(impl.m_Handle, Impl::CursorPosCallback);
			glfwSetDropCallback(impl.m_Handle, Impl::DropCallback);
		glfwSetWindowContentScaleCallback(impl.m_Handle, Impl::ContentScaleCallback);
			// 事件驱动渲染的唤醒源：焦点 / 光标进入 / 尺寸变化 / 系统要求重绘
			glfwSetWindowFocusCallback(impl.m_Handle, Impl::FocusCallback);
			glfwSetCursorEnterCallback(impl.m_Handle, Impl::CursorEnterCallback);
			glfwSetFramebufferSizeCallback(impl.m_Handle, Impl::FramebufferSizeCallback);
			glfwSetWindowRefreshCallback(impl.m_Handle, Impl::WindowRefreshCallback);
			glfwSetWindowIconifyCallback(impl.m_Handle, Impl::IconifyCallback);
			glfwSetWindowMaximizeCallback(impl.m_Handle, Impl::MaximizeCallback);

			// 创建窗口后自动注册到全局引擎（引擎与调用方共享窗口状态）
			Mk::mkui<window>::RegistrationWindow().Registration(m_Impl);
		}

		// 补注册进指定引擎：WindowT 为派生类时，MainWindow<WindowT> 的引擎是 mkui<WindowT>，
		// 而构造函数只注册了 mkui<Mk::window>（兼容旧入口），由此补一次（是否重复由调用方用 if constexpr 判断）
		template<typename Engine>
		void registerTo(Engine& engine) const {
			if(m_Impl) engine.Registration(m_Impl);
		}

		// 源对象仍然可用：所有操作委托给共享状态


	// 视图挂载（Qt setCentralWidget 语义）：窗口每帧自动 wg2::layout(root, 内容区)，应用零回调。
	// 每帧逻辑（拉数据/计时）用 onFrame() 注册：组合面只放控件，非 UI 节点不进树。
	// 同 root 重复挂载幂等（帧内回调中调用安全）；root 须与 run() 同寿（对象地址 = 稳定 ImGui ID）。
	template<class W>
	requires wg2::StaticWidget<std::remove_cvref_t<W>>
	void setCentralWidget(W& root, float padX = 0.0f, float padY = 0.0f) {
		if(m_Impl) {
			void* p = static_cast<void*>(&root);
			if(m_Impl->m_CentralRoot == p) return;   // 幂等：同 root 重复挂载直接跳过
			m_Impl->m_CentralRoot = p;
			m_Impl->m_CentralPadX = padX;
			m_Impl->m_CentralPadY = padY;
			m_Impl->m_CentralFn = [&root](const wg2::Rect& r) { wg2::layout(root, r); };
			m_Impl->wake();
		}
	}

	// —— 窗口状态持久化（位置/尺寸/最大化）——
	WindowLayout layoutState() const {
		WindowLayout l;
		if (!m_Impl || !m_Impl->m_Handle) return l;
		glfwGetWindowPos(m_Impl->m_Handle, &l.x, &l.y);
		glfwGetWindowSize(m_Impl->m_Handle, &l.width, &l.height);
		l.maximized = glfwGetWindowAttrib(m_Impl->m_Handle, GLFW_MAXIMIZED) != 0;
		return l;
	}

	// 布局合法性：尺寸必须为正，且「标题栏」要落在某个显示器的工作区内、窗口主体至少露出一点。
	// 坏数据（例如全 0 的 layout.txt）或换了分辨率/拔掉显示器后的越界位置都判为不可达，
	// 避免窗口被恢复到屏幕外、标题栏点不到导致无法拖动。
	bool layoutReachable(const WindowLayout& l) const {
		if (!m_Impl || !m_Impl->m_Handle) return false;
		if (l.width <= 0 || l.height <= 0) return false;
		int fl = 0, ft = 0, fr = 0, fb = 0;
		glfwGetWindowFrameSize(m_Impl->m_Handle, &fl, &ft, &fr, &fb);
		const int wx = l.x - fl;                 // glfw 位置是客户区左上角，换成含边框的整窗矩形
		const int wy = l.y - ft;
		const int ww = l.width + fl + fr;
		const int wh = l.height + ft + fb;
		const int th = std::max(1, ft);          // 标题栏高度
		int count = 0;
		GLFWmonitor** monitors = glfwGetMonitors(&count);
		if (!monitors) return false;
		for (int i = 0; i < count; ++i) {
			int mx = 0, my = 0, mw = 0, mh = 0;
			glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
			const int ix = std::max(wx, mx);
			const int ax = std::min(wx + ww, mx + mw);
			const bool title_in = wy >= my && wy + th <= my + mh && ax - ix >= 160;
			const bool body_in = wy + wh > my && wy < my + mh;
			if (title_in && body_in) return true;
		}
		return false;
	}

	// 没有可用布局时把窗口居中到主显示器工作区：保证标题栏可见、可拖动
	void centerOnPrimaryMonitor() {
		if (!m_Impl || !m_Impl->m_Handle) return;
		GLFWmonitor* mon = glfwGetPrimaryMonitor();
		if (!mon) return;
		int mx = 0, my = 0, mw = 0, mh = 0;
		glfwGetMonitorWorkarea(mon, &mx, &my, &mw, &mh);
		int ww = 0, wh = 0;
		glfwGetWindowSize(m_Impl->m_Handle, &ww, &wh);
		glfwSetWindowPos(m_Impl->m_Handle,
			mx + std::max(0, (mw - ww) / 2), my + std::max(0, (mh - wh) / 2));
	}

	void restoreLayout(const WindowLayout& l) {
		if (!m_Impl || !m_Impl->m_Handle) return;
		if (l.maximized) {
			glfwMaximizeWindow(m_Impl->m_Handle);
			return;
		}
		if (l.width > 0 && l.height > 0) glfwSetWindowSize(m_Impl->m_Handle, l.width, l.height);
		if (layoutReachable(l)) {
			glfwSetWindowPos(m_Impl->m_Handle, l.x, l.y);
		} else {
			centerOnPrimaryMonitor();   // 尺寸/位置越界：不套用不可见的位置，改成居中（标题栏可见）
		}
	}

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

	// 系统文件拖入：注册回调（路径列表）；回调在 UI 线程（GLFW 事件分发）里调用
	template <class F>
	void onFilesDropped(F&& fn) {
		if (m_Impl) m_Impl->m_DropFn = std::forward<F>(fn);
	}

	// 当前帧中央布局矩形（窗口局部坐标：内容区起点 + pad 增量；须在帧内调用，手动布局应用按需取）。
	// 与每帧传给控件树的 Rect 同一约定（窗口局部坐标，非屏幕坐标；确需屏幕坐标时再经 GetCursorScreenPos 换算）
	wg2::Rect contentRect() const {
		if(!m_Impl) return {};
		const ImVec2 p = ImGui::GetCursorPos();
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		return wg2::Rect{
			p.x + m_Impl->m_CentralPadX, p.y + m_Impl->m_CentralPadY,
			std::max(0.0f, avail.x - m_Impl->m_CentralPadX * 2.0f),
			std::max(0.0f, avail.y - m_Impl->m_CentralPadY * 2.0f)};
	}


// 切换本窗口主题（每窗口独立 ImGui 上下文，可各持一套皮肤）。
		// 换肤不换字号：字体不动，几何按当前生效字号推导
		void setTheme(const wg2::Theme& theme) {
			if(m_Impl && m_Impl->m_Handle) {
				m_Impl->m_Theme = theme;
				m_Impl->m_Theme.fontSize = m_Impl->m_TargetFontSize;
				wg2::applyTheme(m_Impl->m_ImGuiContext, m_Impl->m_Theme);
				m_Impl->wake();   // 新皮肤已生效：需要重绘一帧
			}
		}

		// 当前生效字号（px，自适应比例/重缩放后的实际值）；除以设计字号即当前 UI 缩放
		float fontSize() const { return m_Impl && m_Impl->m_Handle ? m_Impl->m_TargetFontSize : 0.0f; }

		// 已渲染帧数（1 起）：动画/计数类显示直接拉取，无需外部计数器
		unsigned long long frameIndex() const { return m_Impl ? m_Impl->m_FrameIndex : 0; }

		// —— 运行时字号自适应 API ——

		// 显式换字号：把该字号记为新的设计基线并立即生效（几何等比联动）。
		// 1.92 动态图集按需栅格化，换字号不再重建图集；任意时机可调（含 UI 回调内），下一帧生效
		void rescale(float fontSize) {
			if(m_Impl) {
				m_Impl->requestRescale(fontSize);
			}
		}

		// 自适应总开关（默认关，测试保持确定性）：开启后——
		//   跨屏拖动/系统缩放变化：字号与窗口尺寸同步重标定（动态图集按新像素密度栅格化，无重建）；
		//   窗口尺寸变化：按「比例 = min(宽/构造宽, 高/构造高)」用 style.FontScaleMain 无级缩放（0.70~1.60），
		//   字体按请求字号即时栅格化 → 任意比例都清晰（见 processAdaptiveScaling）
		void setAutoScaleFont(bool on) {
			if(m_Impl) {
				m_Impl->m_AutoScaleFont = on;
			}
		}

		// 自定义字体装入链（字号 → 装入字体，返回是否成功）。
		// 设置后立即重装一次字体集（替换初始默认链）。
		// loader 须在调用方保持有效；之后重装字体都走它
		void setFontLoader(std::function<bool(float)> loader) {
			if(m_Impl && loader) {
				m_Impl->m_FontLoader = std::move(loader);
				m_Impl->m_FontCacheDirty = true;   // 装入链变化：下一帧重装字体集
				m_Impl->requestRescale(m_Impl->m_TargetFontSize);
			}
		}

		// 追加辅助字体（声明式传参）：默认中文链（或自定义装载器）之后按 scale×基准字号装载，
		// 装载时把句柄写回 out（可为空）；注册即重装字体集（同 setFontLoader 语义）
		// 查询已装载的辅助字体（index 按 addAuxFont 注册顺序；未装载返回 nullptr）
		ImFont* auxFont(std::size_t index = 0) const {
			if(!m_Impl || index >= m_Impl->m_AuxFonts.size()) return nullptr;
			return m_Impl->m_AuxFonts[index].baked;
		}

		void addAuxFont(float scale, ImFont** out = nullptr) {
			if(m_Impl) {
				m_Impl->m_AuxFonts.push_back({scale, out});
				m_Impl->m_FontCacheDirty = true;   // 辅助字体集合变化：下一帧重装字体集
				m_Impl->requestRescale(m_Impl->m_TargetFontSize);
			}
		}

		// 注册式快捷键：引擎每帧轮询（修饰键精确匹配，触发即回调；须在 run() 前注册）
		void addShortcut(ImGuiKey key, std::function<void()> fn,
			bool ctrl = false, bool shift = false, bool alt = false) {
			if(m_Impl) m_Impl->m_Shortcuts.push_back({key, ctrl, shift, alt, std::move(fn)});
		}

		// 每帧逻辑：引擎在 user UI 之前分发（布局之前执行 → 本帧几何用得到新状态）。
		// 与控件树解耦：不占布局空间、不进 at<> 路径；须在 run() 前注册（回调里新增的下一帧生效）。
		void onFrame(std::function<void()> fn) {
			if(m_Impl) m_Impl->m_FrameFns.push_back(std::move(fn));
		}

		// 连续渲染（关闭事件驱动）：整个窗口始终出帧，默认关。
		// 适合"整页都在动"的场景（实时监控面板 / 游戏 HUD）；单个控件或单页动画优先用
		// wg2::requestFrame()——它只在需要时续帧，动画结束自动停。
		void setContinuousRendering(bool on) {
			if(m_Impl) m_Impl->m_ContinuousRendering = on;
		}
		bool continuousRendering() const {
			return m_Impl && m_Impl->m_ContinuousRendering;
		}

		// 请求下一帧（事件驱动渲染）：窗口默认只在有输入/状态变化时出帧；
		// 应用层在异步任务完成、定时器到期等「非输入引起的变化」后调用它，界面才会刷新。
		void requestFrame() {
			if(m_Impl) m_Impl->wake();
		}

		// 文件对话框托管：引擎每帧 poll（dlg 须与 run() 同寿），完成即回调结果路径
		template<typename Dlg>
		void watchFileDialog(Dlg& dlg, std::function<void(std::string)> onDone) {
			if(m_Impl) {
				Impl* impl = m_Impl.get();
				m_Impl->m_FileWatchers.push_back([&dlg, fn = std::move(onDone), impl]() mutable {
					std::string path;
					if(dlg.poll(path)) {
						fn(std::move(path));
						if(impl) impl->wake();   // 结果已写入应用状态：立刻出新帧
					}
				});
			}
		}

		// 显示窗口（GLFW 创建即可见；窗口被隐藏后可重新显示）
		void show() {
			if(auto* h = getHandle()) {
				glfwShowWindow(h);
			}
			if(m_Impl) m_Impl->wake();   // 重新显示：必须重绘一帧
		}

		// 隐藏窗口（show() 可重新显示）
		void hide() {
			if(auto* h = getHandle()) {
				glfwHideWindow(h);
			}
			if(m_Impl) m_Impl->wake();
		}

		// 窗口当前是否可见（隐藏后 show() 可恢复）
		bool visible() const {
			return m_Impl && m_Impl->visible();
		}

		// 建窗是否成功（GLFW/GLAD 初始化失败或已 close() 时为 false：
		// false 时所有窗口 API 安全空转、窗口不注册进引擎，应用应跳过 UI 启动流程）
		bool valid() const {
			return m_Impl && m_Impl->m_Handle != nullptr;
		}

		// 关闭前回调（窗口销毁前调用一次；保存窗口布局等需要句柄的场景用）
		void onClose(std::function<void()> fn) {
			if(m_Impl) m_Impl->m_OnClose = std::move(fn);
		}

		// 请求关闭（不立即销毁）：下一轮引擎循环才真正关闭并清理，帧内调用安全
		void requestClose() {
			if(auto* h = getHandle()) {
				glfwSetWindowShouldClose(h, true);
			}
			if(m_Impl) m_Impl->wake();   // 唤醒引擎，尽快走关闭清理
		}

		// X 按钮语义：true = 只隐藏（检查器/否决模式），false = 默认请求关闭
		void setCloseHides(bool on) {
			if(auto* h = getHandle()) {
				if(on) {
					glfwSetWindowCloseCallback(h, [](GLFWwindow* w) {
						glfwSetWindowShouldClose(w, GLFW_FALSE);   // 否决：不进引擎销毁流程
						glfwHideWindow(w);                          // 只是隐藏
					});
				} else {
					glfwSetWindowCloseCallback(h, nullptr);        // 恢复默认：X = 请求关闭
				}
			}
		}

		// 子窗口挂载到父窗口：父窗口关闭 → 子窗口跟随关闭；子窗口点 X = 隐藏（生命周期随父）。
		// 父窗口持有子窗口的共享引用——应用侧的窗口对象可以是局部变量
		void mountChild(window& child) {
			if(m_Impl && child.m_Impl && m_Impl != child.m_Impl) {
				m_Impl->m_Children.push_back(child.m_Impl);
				if(GLFWwindow* ch = child.getHandle()) {
					glfwSetWindowCloseCallback(ch, [](GLFWwindow* w) {
						glfwSetWindowShouldClose(w, GLFW_FALSE);
						glfwHideWindow(w);
					});
				}
			}
		}

		// 关闭窗口：真正销毁 GLFW 窗口与 ImGui 上下文，所有共享句柄同步失效
		void close() {
			if(m_Impl) {
				m_Impl->close();
			}
		}

		GLFWwindow* getHandle() const {
			return m_Impl ? m_Impl->m_Handle : nullptr;
		}

		// 手动渲染一帧（引擎 run() 内部直接驱动 Impl::render，一般无需手动）。
		// 事件驱动后 render() 会跳过"不需要新帧"的窗口；手动调用语义是"我要一帧"，先唤醒再渲染。
		void render() {
			if(m_Impl) {
				m_Impl->wake();
				m_Impl->render();
			}
		}

		// 帧率上限（fps；<= 0 不限制，默认 = 主显示器刷新率）。
		// vsync 在窗口化合成/混合显卡下可能不生效，此上限是"不空转"的兜底：引擎每轮渲染后按节拍等待。
		void setFrameLimit(float fps) {
			if(m_Impl) m_Impl->m_FrameLimitFps = fps > 0.0f ? fps : 0.0f;
		}
		float frameLimit() const {
			return m_Impl ? m_Impl->m_FrameLimitFps : 0.0f;
		}

		// 垂直同步开关（默认开）：记录状态并立即对当前 GL 上下文生效，可运行时调用
		void setVsync(bool on) {
			if(!m_Impl) return;
			m_Impl->m_Vsync = on;
			if(m_Impl->m_Handle) {
				glfwMakeContextCurrent(m_Impl->m_Handle);
				glfwSwapInterval(on ? 1 : 0);
			}
		}

		bool shouldClose() const {
			return m_Impl && m_Impl->shouldClose();
		}

	private:
		std::shared_ptr<Impl> m_Impl;
	};

	// 窗口默认尺寸 = 主显示器工作区百分比（上限 maxW×maxH）：
	// 小屏不超出工作区、大屏饱满；取不到显示器信息时退回上限值
	inline std::pair<int, int> workAreaSize(float fracW, float fracH, int maxW, int maxH) {
		GLFWmonitor* m = glfwGetPrimaryMonitor();
		if(!m) return {maxW, maxH};
		int wx = 0, wy = 0, ww = 0, wh = 0;
		glfwGetMonitorWorkarea(m, &wx, &wy, &ww, &wh);
		if(ww <= 0 || wh <= 0) return {maxW, maxH};
		return {std::min(maxW, (int)(ww * fracW)), std::min(maxH, (int)(wh * fracH))};
	}
} // namespace Mk
