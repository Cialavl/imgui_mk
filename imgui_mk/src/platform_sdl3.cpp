module;
#include "frame_stats.h"
#include "sdl_window.h"
#include "native_calls.h"
#include <SDL3/SDL_vulkan.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

module mkui;
import std;
import :backend;
import :engine;

namespace {
std::mutex eventMutex;
unsigned windows{};
Uint32 wakeEvent{};
constexpr auto property = "mkui.window.events";

#ifdef _WIN32
// Windows 可能把毫秒级超时延长到下一次系统时钟节拍。短帧等待用相对
// 高精度计时器，同时监听原生消息和从其他线程直接推入 SDL 的事件。
struct FrameWait {
	HANDLE timer{}, posted{};

	static bool SDLCALL signal(void* data, SDL_Event* event) {
		if (event->type != SDL_EVENT_POLL_SENTINEL) SetEvent(static_cast<HANDLE>(data));
		return true;
	}

	void open() {
		timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
		if (!timer) return;
		posted = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (posted && !SDL_AddEventWatch(signal, posted)) {
			CloseHandle(posted);
			posted = nullptr;
		}
	}

	void close() {
		if (posted) {
			SDL_RemoveEventWatch(signal, posted);
			CloseHandle(posted);
		}
		if (timer) CloseHandle(timer);
		timer = posted = nullptr;
	}

	bool wait(double seconds) {
		if (!posted || seconds >= .05) return false;
		LARGE_INTEGER due{};
		due.QuadPart = -static_cast<LONGLONG>(std::ceil(seconds * 10000000));
		if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) return false;
		HANDLE events[]{timer, posted};
		auto result = MsgWaitForMultipleObjectsEx(2, events, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
		if (result != WAIT_OBJECT_0) CancelWaitableTimer(timer);
		return result != WAIT_FAILED;
	}
} frameWait;
#endif

void route(SDL_Window* window, SDL_Event& event) {
	if (!window) return;
	if ((event.type == SDL_EVENT_TEXT_INPUT || event.type == SDL_EVENT_TEXT_EDITING)
		&& SDL_GetKeyboardFocus() != window) return;
	auto* sink = static_cast<mkui_native::SdlEvents*>(
		SDL_GetPointerProperty(SDL_GetWindowProperties(window), property, nullptr));
	if (!sink || !sink->context) return;
	if (sink->blocked && (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
		(event.type >= SDL_EVENT_KEY_DOWN && event.type <= SDL_EVENT_MOUSE_WHEEL) ||
		(event.type >= SDL_EVENT_DROP_FILE && event.type <= SDL_EVENT_DROP_COMPLETE))) return;
	auto* previous = ImGui::GetCurrentContext();
	ImGui::SetCurrentContext(sink->context);
	if ((event.type >= SDL_EVENT_DISPLAY_FIRST && event.type <= SDL_EVENT_DISPLAY_LAST)
		|| event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED
		|| event.type == SDL_EVENT_WINDOW_RESTORED || event.type == SDL_EVENT_WINDOW_SHOWN)
		sink->displayChanged = true;
	switch (event.type) {
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED: sink->close = true; break;
	case SDL_EVENT_DROP_BEGIN: sink->files.clear(); break;
	case SDL_EVENT_DROP_FILE:
		if (event.drop.data) sink->files.emplace_back(event.drop.data);
		break;
	case SDL_EVENT_DROP_COMPLETE:
		if (!sink->files.empty()) sink->drops.emplace_back(std::exchange(sink->files, {}));
		break;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		sink->resetInput = true;
		if (SDL_TextInputActive(window)) SDL_StopTextInput(window);
		break;
	}
	// 窗口显隐、尺寸和焦点事件也会被 ImGui 接受，不能计作用户输入。
	const bool input = (event.type >= SDL_EVENT_KEY_DOWN && event.type <= SDL_EVENT_TEXT_INPUT)
		|| (event.type >= SDL_EVENT_MOUSE_MOTION && event.type <= SDL_EVENT_MOUSE_WHEEL)
		|| (event.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && event.type <= SDL_EVENT_GAMEPAD_BUTTON_UP);
	if (ImGui_ImplSDL3_ProcessEvent(&event) && input && !sink->inputAt) {
		sink->dispatchAt = Mk::wg2::backend::Now();
		const auto now = SDL_GetTicksNS();
		const auto sent = event.common.timestamp;
		sink->inputAt = sink->dispatchAt - (sent && sent <= now ? double(now - sent) / 1e9 : 0.);
	}
	sink->dirty = true;
	ImGui::SetCurrentContext(previous);
}

void dispatch(SDL_Event& event) {
	if (event.type == wakeEvent) return;
	if (event.type == SDL_EVENT_QUIT) return Mk::engine().quit();
	if (auto* window = SDL_GetWindowFromEvent(&event)) return route(window, event);
	if (event.type >= SDL_EVENT_DISPLAY_FIRST && event.type <= SDL_EVENT_DISPLAY_LAST) {
		int count{};
		auto** list = SDL_GetWindows(&count);
		for (int i = 0; i < count; ++i) route(list[i], event);
		SDL_free(list);
	} else if (event.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && event.type <= SDL_EVENT_GAMEPAD_REMAPPED) {
		route(SDL_GetKeyboardFocus(), event);
	}
}

void ime(ImGuiContext*, ImGuiViewport* viewport, ImGuiPlatformImeData* data) {
	auto* w = SDL_GetKeyboardFocus();
	if (!w || SDL_GetWindowID(w) != static_cast<SDL_WindowID>(reinterpret_cast<std::uintptr_t>(viewport->PlatformHandle))) return;
	if (data->WantTextInput || data->WantVisible) {
		SDL_Rect area{int(data->InputPos.x), int(data->InputPos.y), 1, int(data->InputLineHeight)};
		SDL_SetTextInputArea(w, &area, 0);
		if (!SDL_TextInputActive(w)) SDL_StartTextInput(w);
	} else if (SDL_TextInputActive(w)) SDL_StopTextInput(w);
}
} // namespace

namespace Mk::wg2::backend {
bool AcquireWindowBackend() {
	std::lock_guard lock(eventMutex);
	if (!windows) {
		if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return false;
		if (!SDL_Vulkan_LoadLibrary(nullptr)) { SDL_QuitSubSystem(SDL_INIT_VIDEO); return false; }
		wakeEvent = SDL_RegisterEvents(1);
#ifdef _WIN32
		frameWait.open();
#endif
	}
	++windows;
	return true;
}

void ReleaseWindowBackend(bool) {
	std::lock_guard lock(eventMutex);
	if (!windows || --windows) return;
#ifdef _WIN32
	frameWait.close();
#endif
	SDL_Vulkan_UnloadLibrary();
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool PostEmptyEvent() noexcept {
	std::lock_guard lock(eventMutex);
	if (!windows || !wakeEvent) return false;
	SDL_Event event{};
	event.type = wakeEvent;
	return SDL_PushEvent(&event);
}

void PollEvents() {
	const auto begin = mkui_native::platformCalls.onWait ? Now() : 0;
	SDL_Event event;
	while (SDL_PollEvent(&event)) dispatch(event);
	if (begin && Now() - begin > .004)
		mkui_native::frameStat(stderr, "[bench] pump=%.3fms at=%.6f\n", (Now() - begin) * 1000, begin);
}
void WaitEventsTimeout(double seconds) {
	if (!(seconds > 0)) return PollEvents();
	seconds = std::min(seconds, std::numeric_limits<int>::max() / 1000.);
	auto sample = mkui_native::platformCalls.onWait;
	const auto begin = sample ? Now() : 0;
	SDL_Event event;
#ifdef _WIN32
	if (!frameWait.wait(seconds))
#endif
	{
		if (SDL_WaitEventTimeout(&event, static_cast<int>(std::ceil(seconds * 1000)))) dispatch(event);
	}
	if (sample) sample(seconds, Now() - begin);
	PollEvents();
}
double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void SleepSeconds(double seconds) { std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }
} // namespace Mk::wg2::backend

extern "C++" {
namespace mkui_native {
void notifyUI() noexcept { Mk::wg2::backend::PostEmptyEvent(); }

bool attachSDL(SDL_Window* w, SdlEvents& events) {
	events.context = ImGui::GetCurrentContext();
	if (!SDL_SetPointerProperty(SDL_GetWindowProperties(w), property, &events)) return false;
	if (!ImGui_ImplSDL3_InitForVulkan(w)) return false;
	ImGui::GetPlatformIO().Platform_SetImeDataFn = ime;
	ImGui_ImplSDL3_SetMouseCaptureMode(ImGui_ImplSDL3_MouseCaptureMode_Disabled);
	SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "1");
	return true;
}

void detachSDL(SDL_Window* w) {
	SDL_ClearProperty(SDL_GetWindowProperties(w), property);
	if (SDL_TextInputActive(w)) SDL_StopTextInput(w);
	if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplSDL3_Shutdown();
}

void newSDLFrame(SDL_Window* w) {
	auto& io = ImGui::GetIO();
	// SDL owns automatic drag capture. Only the hovered context can change the OS cursor.
	const auto flags = io.ConfigFlags;
	if (SDL_GetMouseFocus() != w) io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	if (SDL_GetKeyboardFocus() != w) io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
	ImGui_ImplSDL3_NewFrame();
	io.ConfigFlags = flags;
}

// The work area can be queried before creating the first native window.
SDL_Rect primaryArea() {
	SDL_Rect r{};
	if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &r);
		SDL_QuitSubSystem(SDL_INIT_VIDEO);
	}
	return r;
}

float primaryScale() {
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return 1;
	const auto scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	return scale > 0 ? scale : 1;
}
} // namespace mkui_native
}
