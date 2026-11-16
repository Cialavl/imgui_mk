#pragma once
#include <imgui_mk/windowRendereren.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/style.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/font.h>
#include <imgui_mk/ui/wg2/texture.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <type_traits>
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
#pragma comment(lib, "imm32.lib")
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
		return true;
	}

	class window {
	public:
		// 窗口实际状态（GLFW 句柄 + ImGui 上下文）。window 是共享句柄：
		// 引擎与调用方共同持有 Impl；close() 会立即销毁 GLFW 窗口与 ImGui 上下文，
		// 但 Impl 对象本身存活到最后一个 shared_ptr 释放（释放时再次 close() 为空操作）。
		struct Impl {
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
			std::function<void(std::vector<std::string>)> m_DropFn;   // 系统文件拖入（onFilesDropped 注册）
			struct AuxFont { float scale; ImFont** out; ImFont* baked = nullptr; };   // 追加字体（重烘焙后写回 baked 与 out）
			std::vector<AuxFont> m_AuxFonts;
			std::vector<std::shared_ptr<Impl>> m_Children;  // 挂载的子窗口（mountChild；父关随关，生命周期随父）

			// —— 运行时字号自适应状态（见 rescale/processAdaptiveScaling）——
			wg2::Theme m_Theme;                       // 当前已应用主题（字号保持实际烘焙值）
			float m_BaseFontSize = 0.0f;              // 设计字号（构造字号 / 构造时窗口 contentScale）
			float m_ContentScale = 1.0f;              // 当前窗口所在显示器缩放（跨屏时由回调更新）
			float m_RefW = 0.0f, m_RefH = 0.0f;       // 构造时窗口尺寸：尺寸比例基准（该尺寸下比例 = 1.0）
			float m_LastBakedSize = 0.0f;             // 实际烘焙字号（图集位图尺寸；只在 DPI/显式请求时变）
			float m_TargetFontSize = 0.0f;            // 当前生效字号（= 烘焙字号 × io.FontGlobalScale）
			float m_PendingScale = 0.0f;              // >0：contentScale 回调置位，帧内安全处理
			float m_PendingRescale = -1.0f;             // >0：请求重烘焙（帧内安全时机执行）
			bool m_ForceRescale = false;              // 跨屏 DPI 变化：跳过稳定等待立即重烘焙
			bool m_AutoScaleFont = false;             // 自适应总开关（跨屏 DPI + 尺寸比例）
			wg2::Theme m_PendingTheme;                  // 待应用主题（引擎广播 requestTheme 置位）
			bool m_ThemePending = false;
			unsigned long long m_FrameIndex = 0;   // 已渲染帧数（1 起）
			std::function<bool(float)> m_FontLoader;  // 字号 → 装入字体图集；空 = 默认 CJK 链
			bool m_Vsync = true;                      // 垂直同步开关（默认开；setVsync 可运行时切换）

			~Impl() {
				close();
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
				// 1x 采样：字体图集是换字号的主要开销来源
				ImFontConfig cfg;
				cfg.OversampleH = 1;
				cfg.OversampleV = 1;
				cfg.PixelSnapH = true;
				const ImWchar* ranges = wg2::fontGlyphRanges();
				for(const char* path : cjkFonts) {
					if(io.Fonts->AddFontFromFileTTF(path, fontSize, &cfg, ranges)) {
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
					mono = io.Fonts->AddFontFromFileTTF(path, px);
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
					if(io.Fonts->AddFontFromFileTTF(path, px, &merge,
						   wg2::fontGlyphRanges())) break;
				}
				return mono;
			}

			// 请求重烘焙：任意时机可调（含 UI 回调内），实际执行延迟到下一帧
			// render 顶部（NewFrame 之前）——回调内立即销毁字体纹理会让本帧
			// RenderDrawData 引用已删除的 GL 纹理
			void requestRescale(float fontSize) {
				if(fontSize <= 0.0f) return;
				m_PendingRescale = fontSize;
			}

			// 请求换肤（引擎 applyThemeAll 广播用）：延迟到本窗口自己帧内应用，
			// 避免在别的窗口帧内切换本窗口上下文（跨窗口安全）
			void requestTheme(const wg2::Theme& t) {
				m_PendingTheme = t;
				m_ThemePending = true;
			}

			// 当前窗口尺寸比例：构造尺寸 = 1.0，夹在 0.70~1.60（宽而矮的窗口取较小者，不会放大到溢出）
			float sizeRatio(int w, int h) const {
				const float ratioW = m_RefW > 0.0f ? static_cast<float>(w) / m_RefW : 1.0f;
				const float ratioH = m_RefH > 0.0f ? static_cast<float>(h) / m_RefH : 1.0f;
				return std::clamp(std::min(ratioW, ratioH), 0.70f, 1.60f);
			}

			// 重烘焙字体图集并按新字号重应用主题（几何随字号自动等比）。
			// 须在 GL 上下文 + ImGui 上下文均为本窗口时调用（render 顶部满足）。
			// rebaseBase：显式请求（rescale/setFontLoader/addAuxFont）为 true——把新字号记为设计
			//   字号基线，避免下一帧 processAdaptiveScaling 按旧基线回滚；尺寸/DPI 自适应路径为
			//   false——target 本来就是从基线推导出来的，反写基线会让比例反复自乘（无限重烘焙）。
			// 只在 DPI 变化 / 显式 rescale 时调用；窗口尺寸比例变化走 applyFontScaleAt（不重建图集）。
			void doRescale(float fontSize, bool rebaseBase = false) {
				if(!m_Handle || !m_ImGuiContext) return;
				glfwMakeContextCurrent(m_Handle);
				ImGui::SetCurrentContext(m_ImGuiContext);
				// 最小化守卫：帧缓冲 0 尺寸时跳过整帧（0 尺寸布局会破坏 ImGui 窗口/ID 栈）
				int fbw = 0, fbh = 0;
				glfwGetFramebufferSize(m_Handle, &fbw, &fbh);
				if(fbw <= 0 || fbh <= 0) return;
				ImGuiIO& io = ImGui::GetIO();
				io.Fonts->Clear();   // 全量重置（含 ConfigData）：ClearFonts 不清配置，重复 Add 会触发 ImGui 断言
				if(m_FontLoader) m_FontLoader(fontSize);
				else defaultFontLoader(fontSize);
				for(auto& aux : m_AuxFonts) {   // 追加字体：等宽编程字体（含常用汉字合并），句柄写回
					if(ImFont* f = loadMonoFont(fontSize * aux.scale)) {
						aux.baked = f;
						if(aux.out) *aux.out = f;
					}
				}
				// 销毁旧字体纹理：GL 后端在下一次 NewFrame 检测到空纹理会自动重建
				ImGui_ImplOpenGL3_DestroyFontsTexture();
				m_Theme.fontSize = fontSize;
				m_LastBakedSize = fontSize;
				m_TargetFontSize = fontSize;
				io.FontGlobalScale = 1.0f;   // 图集已按目标字号烘焙，不再额外缩放
				// 显式重烘焙 = 新的设计字号基线：按 contentScale × 当前尺寸比例归一，
				// 使下一帧 processAdaptiveScaling 的 target 恰为 fontSize（保持 DPI 语义）；
				// 若只除以 contentScale，比例 ≠ 1 时 target 会被比例再乘一次而反复重烘焙
				if(rebaseBase) {
					int w = 0, h = 0;
					glfwGetWindowSize(m_Handle, &w, &h);
					const float denom = m_ContentScale * sizeRatio(w, h);
					if(denom > 0.0f) m_BaseFontSize = fontSize / denom;
				}
				m_PendingRescale = -1.0f;
				wg2::applyTheme(m_ImGuiContext, m_Theme);
			}

			// 尺寸比例变化：不重建字体图集，只改 io.FontGlobalScale（NewFrame 会按它重算字号）。
			// 拖拽窗口时逐帧平滑缩放，无 ~100ms 图集重建卡顿；代价是极端比例下文字略糊。
			void applyFontScaleAt(float target) {
				if(target <= 0.0f || m_LastBakedSize <= 0.0f) return;
				if(std::fabs(target - m_TargetFontSize) < 0.01f) return;
				m_TargetFontSize = target;
				ImGui::GetIO().FontGlobalScale = target / m_LastBakedSize;
				m_Theme.fontSize = target;   // 几何（内边距/间距/圆角）随生效字号联动
				wg2::applyTheme(m_ImGuiContext, m_Theme);
			}

			// 帧内自适应处理（render 顶部，上下文已安全切到本窗口）：
			//   B 跨屏/系统 DPI：回调置 m_PendingScale → 窗口尺寸按比例同步 + 重烘焙（DPI 变化必须换图集）
			//   C 尺寸比例：比例 = min(宽/构造宽, 高/构造高)——取小者，宽而矮的窗口不会把字号放大到溢出；
			//      目标字号 = 设计字号 × 比例 × contentScale；只改 FontGlobalScale，不再重建图集。
			void processAdaptiveScaling() {
				if(m_PendingRescale > 0.0f) {
					doRescale(m_PendingRescale, true);   // 显式请求：同时重建字号基线
				}
				if(m_PendingScale > 0.0f) {
					const float k = m_PendingScale / m_ContentScale;
					m_ContentScale = m_PendingScale;
					m_PendingScale = 0.0f;
					int w = 0, h = 0;
					glfwGetWindowSize(m_Handle, &w, &h);
					glfwSetWindowSize(m_Handle, (int)(w * k), (int)(h * k));
					m_ForceRescale = true;
				}
				if(!m_AutoScaleFont) return;

				int w = 0, h = 0;
				glfwGetWindowSize(m_Handle, &w, &h);
				const float target = m_BaseFontSize * sizeRatio(w, h) * m_ContentScale;
				if(m_ForceRescale) {
					// DPI 变化：图集必须按新像素密度重建（一次性代价）
					doRescale(target);
					m_ForceRescale = false;
				}
				else {
					applyFontScaleAt(target);
				}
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
			}

			void render() {
				if(!m_Handle) return;
				// 隐藏/最小化窗口不空转：无新帧可产生（引擎据此在全部无帧时等待事件）
				if(!visible() || minimized()) return;

				glfwMakeContextCurrent(m_Handle);
				ImGui::SetCurrentContext(m_ImGuiContext);

				// 最小化守卫：帧缓冲 0 尺寸时跳过整帧（0 尺寸布局会破坏 ImGui 窗口/ID 栈）
				int fbw0 = 0, fbh0 = 0;
				glfwGetFramebufferSize(m_Handle, &fbw0, &fbh0);
				if(fbw0 <= 0 || fbh0 <= 0) return;
				processAdaptiveScaling();   // B/C 字号自适应（重烘焙须在 NewFrame 前）
				if(m_ThemePending) {   // 引擎广播的延迟换肤：本帧上下文即本窗口，安全应用
					m_Theme = m_PendingTheme;
					m_Theme.fontSize = m_TargetFontSize;
					wg2::applyTheme(m_ImGuiContext, m_Theme);
					m_ThemePending = false;
				}

				int display_w = 0, display_h = 0;
				glfwGetFramebufferSize(m_Handle, &display_w, &display_h);
				glViewport(0, 0, display_w > 0 ? display_w : 1, display_h > 0 ? display_h : 1);

				glClearColor(0.11f, 0.11f, 0.11f, 1.0f);
				glClear(GL_COLOR_BUFFER_BIT);

				++m_FrameIndex;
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

				// 注册式机制分发：快捷键轮询 + 文件对话框 poll（user UI 之前，状态变更当帧可见）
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
				if(m_CentralFn) {
					const ImVec2 p = ImGui::GetCursorPos();
					const ImVec2 avail = ImGui::GetContentRegionAvail();
					m_CentralFn(wg2::Rect{
						p.x + m_CentralPadX, p.y + m_CentralPadY,
						std::max(0.0f, avail.x - m_CentralPadX * 2.0f),
						std::max(0.0f, avail.y - m_CentralPadY * 2.0f)});
				}
				ImGui::End();

				ImGui::Render();
				ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
				glfwSwapBuffers(m_Handle);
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
				ImGui::SetCurrentContext(impl->m_ImGuiContext);
				ImGui_ImplGlfw_MouseButtonCallback(win, button, action, mods);
			}
			static void ScrollCallback(GLFWwindow* win, double xoffset, double yoffset) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				ImGui::SetCurrentContext(impl->m_ImGuiContext);
				ImGui_ImplGlfw_ScrollCallback(win, xoffset, yoffset);
			}
			static void KeyCallback(GLFWwindow* win, int key, int scancode, int action, int mods) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				ImGui::SetCurrentContext(impl->m_ImGuiContext);
				ImGui_ImplGlfw_KeyCallback(win, key, scancode, action, mods);
			}
			static void CharCallback(GLFWwindow* win, unsigned int c) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				ImGui::SetCurrentContext(impl->m_ImGuiContext);
				ImGui_ImplGlfw_CharCallback(win, c);
			}
			static void CursorPosCallback(GLFWwindow* win, double x, double y) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_ImGuiContext) return;
				ImGui::SetCurrentContext(impl->m_ImGuiContext);
				ImGui_ImplGlfw_CursorPosCallback(win, x, y);
			}
			// 跨屏拖动/系统缩放变化：只记录新比例（回调线程/时机不安全，
			// 不碰 GL 与 ImGui），下一帧 render 顶部统一处理
			static void ContentScaleCallback(GLFWwindow* win, float xscale, float) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_AutoScaleFont || xscale <= 0.0f) return;
				impl->m_PendingScale = xscale;
			}
			// 系统文件拖入：转交应用回调（路径列表）
			static void DropCallback(GLFWwindow* win, int count, const char** paths) {
				auto impl = static_cast<Impl*>(glfwGetWindowUserPointer(win));
				if(!impl || !impl->m_DropFn) return;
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

			// 全局默认主题（setDefaultTheme 须在首个窗口创建前调用；此处读取烘焙）
			impl.m_Theme = wg2::defaultTheme();
			const wg2::Theme& theme = impl.m_Theme;

			// 按主题字号加载默认字体链（中文全量字形，见 defaultFontLoader）
			Impl::defaultFontLoader(theme.fontSize);

			// 自适应状态初始化：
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
			impl.m_BaseFontSize = theme.fontSize / impl.m_ContentScale;
			impl.m_LastBakedSize = theme.fontSize;
			impl.m_TargetFontSize = theme.fontSize;

			// 应用默认主题（几何随 fontSize 等比），可用 setTheme 换肤
			wg2::applyTheme(impl.m_ImGuiContext, theme);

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
	// 每帧逻辑不暴露为窗口回调：用 wg2::Update<Id> 控件放进树里（不占空间，draw 时执行）。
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

	void restoreLayout(const WindowLayout& l) {
		if (!m_Impl || !m_Impl->m_Handle) return;
		if (l.maximized) {
			glfwMaximizeWindow(m_Impl->m_Handle);
			return;
		}
		if (l.width > 0 && l.height > 0) glfwSetWindowSize(m_Impl->m_Handle, l.width, l.height);
		glfwSetWindowPos(m_Impl->m_Handle, l.x, l.y);
	}

	bool saveLayout(const std::string& path) const { return saveWindowLayout(path, layoutState()); }
	bool loadLayout(const std::string& path) {
		WindowLayout l;
		if (!loadWindowLayout(path, l)) return false;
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
		// 换肤不换字号：字体位图不重建，几何按当前烘焙字号推导
		void setTheme(const wg2::Theme& theme) {
			if(m_Impl && m_Impl->m_Handle) {
				m_Impl->m_Theme = theme;
				m_Impl->m_Theme.fontSize = m_Impl->m_TargetFontSize;
				wg2::applyTheme(m_Impl->m_ImGuiContext, m_Impl->m_Theme);
			}
		}

		// 当前烘焙字号（自适应比例/重缩放后的实际值）；除以设计字号即当前 UI 缩放
		float fontSize() const { return m_Impl && m_Impl->m_Handle ? m_Impl->m_TargetFontSize : 0.0f; }

		// 已渲染帧数（1 起）：动画/计数类显示直接拉取，无需外部计数器
		unsigned long long frameIndex() const { return m_Impl ? m_Impl->m_FrameIndex : 0; }

		// —— 运行时字号自适应 API ——

		// 手动重烘焙：按新字号重建字体图集并重应用主题（几何等比联动）。
		// 任意时机可调（含 UI 回调内），下一帧生效
		void rescale(float fontSize) {
			if(m_Impl) {
				m_Impl->requestRescale(fontSize);
			}
		}

		// 自适应总开关（默认关，测试保持确定性）：开启后——
		//   跨屏拖动/系统缩放变化时字号与窗口尺寸同步重标定（立即重烘焙）；
		//   窗口尺寸变化时按「比例 = min(宽/构造宽, 高/构造高)」无级缩放字号（0.70~1.60），
		//   拖动中不重烘焙、尺寸稳定 200ms 且变化 >5% 才重建图集（见 processAdaptiveScaling）
		void setAutoScaleFont(bool on) {
			if(m_Impl) {
				m_Impl->m_AutoScaleFont = on;
			}
		}

		// 自定义字体装入链（字号 → 装入图集，返回是否成功）。
		// 设置后立即按当前字号重烘焙一次（替换初始默认链）。
		// loader 须在调用方保持有效；后续所有 rescale 都走它
		void setFontLoader(std::function<bool(float)> loader) {
			if(m_Impl && loader) {
				m_Impl->m_FontLoader = std::move(loader);
				m_Impl->requestRescale(m_Impl->m_TargetFontSize);
			}
		}

		// 追加辅助字体（声明式传参）：默认中文链（或自定义装载器）之后按 scale×基准字号装载，
		// 每次重烘焙后把句柄写回 out（可为空）；注册即请求重烘焙（同 setFontLoader 语义）
		// 查询已烘焙的辅助字体（index 按 addAuxFont 注册顺序；未烘焙返回 nullptr）
		ImFont* auxFont(std::size_t index = 0) const {
			if(!m_Impl || index >= m_Impl->m_AuxFonts.size()) return nullptr;
			return m_Impl->m_AuxFonts[index].baked;
		}

		void addAuxFont(float scale, ImFont** out = nullptr) {
			if(m_Impl) {
				m_Impl->m_AuxFonts.push_back({scale, out});
				m_Impl->requestRescale(m_Impl->m_TargetFontSize);
			}
		}

		// 注册式快捷键：引擎每帧轮询（修饰键精确匹配，触发即回调；须在 run() 前注册）
		void addShortcut(ImGuiKey key, std::function<void()> fn,
			bool ctrl = false, bool shift = false, bool alt = false) {
			if(m_Impl) m_Impl->m_Shortcuts.push_back({key, ctrl, shift, alt, std::move(fn)});
		}

		// 文件对话框托管：引擎每帧 poll（dlg 须与 run() 同寿），完成即回调结果路径
		template<typename Dlg>
		void watchFileDialog(Dlg& dlg, std::function<void(std::string)> onDone) {
			if(m_Impl) m_Impl->m_FileWatchers.push_back([&dlg, fn = std::move(onDone)]() mutable {
				std::string path;
				if(dlg.poll(path)) fn(std::move(path));
			});
		}

		// 显示窗口（GLFW 创建即可见；窗口被隐藏后可重新显示）
		void show() {
			if(auto* h = getHandle()) {
				glfwShowWindow(h);
			}
		}

		// 隐藏窗口（show() 可重新显示）
		void hide() {
			if(auto* h = getHandle()) {
				glfwHideWindow(h);
			}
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

		// 请求关闭（不立即销毁）：下一轮引擎循环才真正关闭并清理，帧内调用安全
		void requestClose() {
			if(auto* h = getHandle()) {
				glfwSetWindowShouldClose(h, true);
			}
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

		void render() {
			if(m_Impl) {
				m_Impl->render();
			}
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
