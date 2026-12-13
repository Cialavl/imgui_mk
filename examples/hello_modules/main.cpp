// 最小消费方示例：只写 import std; 与 import mkui;，链接 Mk::mkui / imgui_mk。
// SDK 公开入口见 docs/mkui-design.md#engineering。
import std;
import mkui;

int main() {
	const Mk::wg2::Theme theme = Mk::wg2::Theme::dark().withAccent(Mk::wg2::Vec4{0.3f, 0.6f, 1.0f, 1.0f});
	const Mk::wg2::Rect viewport{0.0f, 0.0f, 1280.0f, 720.0f};
	std::println("mkui module demo: viewport={}x{} accent=({:.2f}, {:.2f}, {:.2f}) fontSize={}",
		viewport.w, viewport.h, theme.accent.x, theme.accent.y, theme.accent.z, theme.fontSize);
	return 0;
}
