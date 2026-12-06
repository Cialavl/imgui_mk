#pragma once
#include "events.h"
#include <chrono>
#include <thread>
#include <imgui_mk/windowRendereren.h>
#include <functional>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Mk {

	// 全局引擎模板：按窗口类型实例化，Mk::mkui<WindowT>::RegistrationWindow() 返回引擎单例，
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
			double lastFrame = glfwGetTime();            // 帧率上限的节拍基准
			while (!engine.m_Windows.empty()) {
				// 轮询前兜底：若当前 ImGui 上下文为空（如调用方在循环外手动 close 过窗口），
				// 切到任一存活窗口，避免下面 glfwPollEvents 派发消息时
				// 存活窗口的 WndProc 钩子拿到空上下文（后端无空指针保护）
				if (ImGui::GetCurrentContext() == nullptr) {
					switchToLiveContext(engine);
				}
				// 隐藏/最小化窗口不产生新帧：全部如此时改为带超时等待事件，避免空转吃满 CPU
				if (needsEventPoll(engine)) glfwPollEvents();
				else glfwWaitEventsTimeout(0.1);
				for (auto it = engine.m_Windows.begin(); it != engine.m_Windows.end(); ) {
					if ((*it)->shouldClose()) {
						// 真正关闭：销毁 GLFW 窗口与 ImGui 上下文（调用方持有的句柄同步失效）
						(*it)->close();
						it = engine.m_Windows.erase(it);
						// 多窗口关键保护：close() 尾部 DestroyContext 会把当前上下文清空，
						// 而其它存活窗口的 WndProc 钩子仍装在各自 HWND 上、随消息触发；
						// 必须立刻切到存活窗口的有效上下文，不留空窗期
						if (ImGui::GetCurrentContext() == nullptr) {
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
				// 等待用 glfwWaitEventsTimeout：睡的同时继续收事件（事件队列不丢，输入延迟不变）。
				const double interval = frameIntervalSeconds(engine);
				if (interval > 0.0 && needsEventPoll(engine)) {
					const double target = lastFrame + interval;
					double now = glfwGetTime();
					if (now < target) {
						// 先等事件：睡的同时继续收事件，输入延迟不变
						glfwWaitEventsTimeout(target - now);
						now = glfwGetTime();
						if (now < target) {
							// 事件等待粒度是毫秒级且可能提前返回：剩余时间用 sleep 补齐，避免空转
							std::this_thread::sleep_for(std::chrono::duration<double>(target - now));
							now = glfwGetTime();
						}
					}
					lastFrame = now;
				}
				else {
					lastFrame = glfwGetTime();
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
			if(it == m_States.end()) throw std::runtime_error("mkui: state 未注册");
			return *static_cast<S*>(it->second.get());
		}

		// ===== 类型化事件通道：组件经引擎收发事件（同步派发，帧内调用安全）=====
		// 组件之间不互相持有引用：发送方 emit，接收方 on，各自管自己的数据。
		// 事件通道：组件通过 bus() 收发（框架层统一实现）
		Mk::EventBus& bus() { return m_Bus; }
		static Mk::EventBus& Events() { return RegistrationWindow().bus(); }   // 组件侧便捷入口

		template<class E>
		Mk::EventSubscription on(std::function<void(const E&)> fn) { return m_Bus.on<E>(std::move(fn)); }
		template<class E>
		void emit(const E& e) { m_Bus.emit<E>(e); }

		// ===== 跨窗口联动广播（各窗口在自己帧内应用，避免跨窗口上下文切换）=====
		// requires 守卫：最小契约 Impl（render/shouldClose/close）不实例化这些路径
		template<typename T>
		void applyThemeAll(T&& t) {
			if constexpr (requires(ImplT& i, T&& v) { i.requestTheme(v); }) {
				for(auto& w : m_Windows) w->requestTheme(t);
			}
		}
		template<typename... A>
		void rescaleAll(A&&... a) {
			if constexpr (requires(ImplT& i, A&&... v) { i.requestRescale(v...); }) {
				for(auto& w : m_Windows) w->requestRescale(std::forward<A>(a)...);
			}
		}
		// 首个存活窗口的当前生效字号（无窗口或最小契约 Impl 返回 0）
		float fontSize() const {
			if constexpr (requires(ImplT& i) { i.m_Handle; i.m_TargetFontSize; }) {
				for(const auto& w : m_Windows) {
					if(w->m_Handle) return w->m_TargetFontSize;
				}
			}
			return 0.0f;
		}
	private:
		// 把 ImGui 当前上下文切到任一仍存活的窗口（无存活窗口则不动）。
		// 仅当 Impl 暴露 m_Handle / m_ImGuiContext（真实窗口）时生效；
		// 最小契约 Impl（render/shouldClose/close）无 ImGui 状态，编译期跳过
		static void switchToLiveContext(mkui& engine) {
			if constexpr (requires(ImplT& impl) { impl.m_Handle; impl.m_ImGuiContext; }) {
				for (auto& w : engine.m_Windows) {
					if (w->m_Handle) {
						ImGui::SetCurrentContext(w->m_ImGuiContext);
						return;
					}
				}
			}
		}

		// 本轮是否需要用 glfwPollEvents 主动轮询：
		//   有待关闭窗口（需及时清理）、或有「需要新帧」的可见窗口时为 true；
		//   全部窗口空闲时改为带超时等待事件 —— 空闲窗口不构建、不提交、不 swap，
		//   多窗口下不再每轮各抢一个 vblank（vsync 串行化是帧率被除以窗口数的根源）。
		// 假窗口类型（headless 测试：无 visible/minimized/needsFrame 契约，如 LoopWindow/MinimalWindow）
		// 编译期恒为 true，保持原「每轮 poll」语义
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
		Mk::EventBus m_Bus;
	};

}