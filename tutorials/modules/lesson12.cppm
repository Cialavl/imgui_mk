// 教程 12：扩展你自己的控件。文档：lessons/lesson-12-custom-widgets.md
// 静态控件 = 普通 struct（id / state / hint / policy / draw）——不用继承，写完就能进树。
//
// 模块化（新框架 API）：控件状态槽从旧 WidgetState<> 改为 ChromeSlot chromeSlot{}；
// 缺少该成员时 StaticWidget concept 不成立，编译期直接报错（这是新协议的准入条件）。
export module mkui_tutorial.lesson12;

import std;
import mkui;

using namespace Mk::wg2;

// 自定义控件：徽标行（左徽标 + 右文本），内部仍用框架控件拼装
template<FixedString WId>
struct BadgeRow {
	static constexpr auto id = WId;   // 模板参数不叫 Id，避免遮蔽全局的 Id("...")

	ChromeSlot chromeSlot{};   // 内嵌状态槽：进树控件必须持有（旧写法是 WidgetState<> state）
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

export int run() {
	Mk::MainWindow<> mainWindow("教程12：自定义控件", 1100, 760);

	int clicks = 0;

	VBox<Id("root"),
		BadgeRow<Id("badge1")>,
		BadgeRow<Id("badge2")>,
		HBox<Id("row"), Button<Id("click")>, LabelText<Id("clicks")>>,
		Label<Id("note")>>
		root;

	root.at<Id("badge1")>().badgeRef().text = "[核心]";
	root.at<Id("badge1")>().textRef().text = "自定义控件就是普通 struct，无需继承";
	root.at<Id("badge2")>().badgeRef().text = "[提示]";
	root.at<Id("badge2")>().textRef().text = "hint 决定占位，draw 里用 Rect 摆放子控件";
	root.at<Id("badge2")>().gap = 14.0f;

	root.at<Id("row"), Id("click")>().label = "点我";
	root.at<Id("row"), Id("click")>().onClick = [&] { ++clicks; };
	root.at<Id("row"), Id("clicks")>().name = "点击";
	root.at<Id("row"), Id("clicks")>().valueFn = [&] { return std::to_string(clicks); };

	root.at<Id("note")>().text = "把 BadgeRow 换成自己的布局/绘制逻辑，就是自定义容器";

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
