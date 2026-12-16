module;
#ifdef _WIN32
#include <windows.h> // 崩溃自诊断：未处理异常过滤器 + 栈回溯（只进实现单元的全局模块片段）
#endif
module mkui_gallery;

import std;
import mkui;
import :glyphs;
import :screen;
import :inspector;
import :smoke;

#ifdef _WIN32
namespace {

std::atomic_ullong lastFrame{};

// —— 崩溃自诊断：未处理异常时把异常地址/调用栈/运行状态写盘（调试用）——
// 写盘用 std::ofstream 而非 CRT：模块实现单元统一 import std，不与标准库头混用。
LONG WINAPI CrashHandler(EXCEPTION_POINTERS* ep) {
	std::ofstream f(std::filesystem::temp_directory_path() / "mkui_gallery_crash.txt");
	if (f) {
		f << std::format("exception=0x{:08X} addr=0x{:X}\n",
						 static_cast<unsigned>(ep->ExceptionRecord->ExceptionCode),
						 reinterpret_cast<std::uintptr_t>(ep->ExceptionRecord->ExceptionAddress));
		f << std::format("window frame={}\n", lastFrame.load(std::memory_order_relaxed));
		void* bt[40];
		const USHORT n = RtlCaptureStackBackTrace(0, 40, bt, nullptr);
		for (USHORT i = 0; i < n; ++i) {
			f << std::format("  [{}] 0x{:X}\n", i, reinterpret_cast<std::uintptr_t>(bt[i]));
		}
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

struct CrashDiagnostics {
	LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(CrashHandler);
	~CrashDiagnostics() { SetUnhandledExceptionFilter(previous); }
};

} // namespace
#endif

namespace gallery {
namespace ui = Mk::wg2;

int run(bool smoke) try {
	std::println("[gallery] build {} {}", __DATE__, __TIME__);
	auto& engine = Mk::engine();
	auto& mainWindow = engine.mainWindow();
	mainWindow.setExtraGlyphs(kUiGlyphs);
	mainWindow.setThemeForMonitor(ui::Theme::dark());
	const float dpi = ui::dpiScale();
	const auto [w, h] = Mk::workAreaSize(0.75f, 0.8f, int(1440 * dpi), int(880 * dpi));
	const auto [iw, ih] = Mk::workAreaSize(0.3f, 0.7f, int(420 * dpi), int(640 * dpi));

	Mk::Window<GalleryScreen> main(Mk::Floating{}.size(w, h));
#ifdef _WIN32
	CrashDiagnostics diagnostics;
	main.host().onFrame([main = main.weak()] {
		if (auto* w = main.getWindow())
			lastFrame.store(w->frameIndex(), std::memory_order_relaxed);
	});
#endif
	Mk::Window<InspectorScreen> inspector(main, Mk::Floating().size(iw, ih).center());
	bindGallery(main.weak(), inspector.weak());
	main.show();
	inspector.show();

	if (smoke)
		return runSmoke(main.weak(), inspector.weak());
	return engine.run();
} catch (const std::exception& e) {
	std::cerr << "[gallery] " << e.what() << '\n';
	return 1;
}
} // namespace gallery
