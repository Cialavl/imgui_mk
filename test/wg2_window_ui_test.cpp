module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 窗口层 · 视图挂载只有一种形态：setCentralWidget(root)，窗口每帧自动布局。
// 每帧逻辑走 window::onFrame()（引擎在布局之前分发）；控件树里只放 UI。
// 本文件只做编译期实例化，不创建真实 GLFW 窗口（传 nullptr 提前返回）。

using namespace Mk::wg2;

namespace {

struct Probe {
	static constexpr auto id = Id("probe");
	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {}
	ChromeSlot chromeSlot{};
};

void windowCheck(Mk::window* w, Probe* root) {
	if (!w || !root) return;
	w->onFrame([] {});
	w->setCentralWidget(*root);
}

void mainWindowCheck(Mk::MainWindow<Mk::window>* m, Probe* root) {
	if (!m || !root) return;
	m->onFrame([] {});
	m->setCentralWidget(*root);
}

} // namespace

TEST(Wg2Window, CentralWidgetTakesStaticTreeOnly) {
	windowCheck(nullptr, nullptr);
	mainWindowCheck(nullptr, nullptr);
	SUCCEED();
}
