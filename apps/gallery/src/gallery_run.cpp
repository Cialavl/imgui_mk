module;
#include <windows.h>   // 崩溃自诊断：未处理异常过滤器 + 栈回溯（只进实现单元的全局模块片段）

module mkui_gallery;

import std;
import mkui;
import :app;
import :content;

namespace {

Mk::window* g_win = nullptr;   // 崩溃自诊断读窗口帧序号

// —— 崩溃自诊断：未处理异常时把异常地址/调用栈/运行状态写盘（调试用）——
// 写盘用 std::ofstream 而非 CRT：模块实现单元统一 import std，不与标准库头混用。
LONG WINAPI CrashHandler(EXCEPTION_POINTERS* ep) {
	std::error_code ec;
	const auto dir = std::filesystem::temp_directory_path(ec);
	if (ec) return EXCEPTION_CONTINUE_SEARCH;
	std::ofstream f(dir / "gallery_crash.txt");
	if (f) {
		f << std::format("exception=0x{:08X} addr=0x{:X}\n",
			static_cast<unsigned>(ep->ExceptionRecord->ExceptionCode),
			reinterpret_cast<std::uintptr_t>(ep->ExceptionRecord->ExceptionAddress));
		f << std::format("window frame={}\n", g_win ? g_win->frameIndex() : 0ull);
		void* bt[40];
		const USHORT n = RtlCaptureStackBackTrace(0, 40, bt, nullptr);
		for (USHORT i = 0; i < n; ++i) {
			f << std::format("  [{}] 0x{:X}\n", i, reinterpret_cast<std::uintptr_t>(bt[i]));
		}
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

namespace gallery {

int run() {
	// 构建标识：排查「跑的是不是旧 exe」时看这一行（Debug/Release、编译时间）
	std::println("[gallery] build {} {} ({})", __DATE__, __TIME__,
#ifdef NDEBUG
		"Release"
#else
		"Debug"
#endif
	);

	// 字形范围：常用汉字 + gallery 实际用字（1.92 按需加载，这里只做预载提示）
	Mk::wg2::setExtraGlyphs(kUiGlyphs);

	// 全局主题必须在窗口创建前设置（框架默认主题，进程级）
	Mk::wg2::setDefaultTheme(Mk::wg2::scaledForMonitor(Mk::wg2::Theme::dark()));

	// gallery 主窗口：构造即建窗（框架默认标题/尺寸/字体），并一行挂载组合界面
	GalleryWindow window;

	g_win = &window.getWindow();   // 崩溃诊断用
	SetUnhandledExceptionFilter(CrashHandler);

	window.run();   // 框架主循环
	return 0;
}

} // namespace gallery
