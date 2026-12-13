// 教程 12：扩展你自己的控件。文档：lessons/lesson-12-custom-widgets.md
// 静态控件 = 普通 struct（id / state / hint / policy / draw）——不用继承，写完就能进树。
//
// 模块化（新框架 API）：控件状态槽从旧 WidgetState<> 改为 ChromeSlot chromeSlot{}；
// 缺少该成员时 StaticWidget concept 不成立，编译期直接报错（这是新协议的准入条件）。
export module mkui_tutorial.lesson12;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

// 自定义控件：徽标行（左徽标 + 右文本），内部仍用框架控件拼装
struct BadgeRow {
	ChromeSlot chromeSlot{};
	void visitChildren(auto visit) { visit(badge); visit(text); }
	Label<Id("badge")> badge;
	Label<Id("text")> text;
	float gap = 8.0f;

	Size hint(const Size& avail) const {
		const Size b = badge.hint(Size{0.0f, 0.0f});
		const Size t = text.hint(Size{0.0f, 0.0f});
		return Size{b.w + gap + t.w, std::max(b.h, t.h)};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Size b = badge.hint(Size{0.0f, 0.0f});
		drawWidget(badge, Rect{r.x, r.y, b.w, r.h});
		drawWidget(text, Rect{r.x + b.w + gap, r.y, r.w - b.w - gap, r.h});
	}

	// 方便外部按 id 取子控件（自定义控件也能参与字符串路径访问）
	constexpr Label<Id("badge")>& badgeRef() & { return badge; }
	constexpr Label<Id("text")>& textRef() & { return text; }
};

namespace Lesson12UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		component("badge1"_id, [] { return BadgeRow{}; }),
		component("badge2"_id, [] { return BadgeRow{}; }),
		row("row"_id).children(
			button("click"_id, ""),
			labelText("clicks"_id)),
		label("note"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson12 {
	int clicks = 0;
	Lesson12UI::View window;

	explicit Lesson12(Mk::window& win) : window(win.mountLayout(Lesson12UI::layout())) {
		window["badge1"_id].badgeRef().text = "[核心]";
		window["badge1"_id].textRef().text = "自定义控件就是普通 struct，无需继承";
		window["badge2"_id].badgeRef().text = "[提示]";
		window["badge2"_id].textRef().text = "hint 决定占位，draw 里用 Rect 摆放子控件";
		window["badge2"_id].gap = 14.0f;

		window["row"_id]["click"_id].label = "点我";
		window["row"_id]["click"_id].onClick = [&] { ++clicks; };
		window["row"_id]["clicks"_id].name = "点击";
		window["row"_id]["clicks"_id].valueFn = [&] { return std::to_string(clicks); };

		window["note"_id].text = "把 BadgeRow 换成自己的布局/绘制逻辑，就是自定义容器";
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson12>("教程12：自定义控件", 1100, 760);
	screen.show();
	return engine.run();
}
