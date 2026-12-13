// 窗口级布局示例（见 docs/mkui-design.md#layout）
//   · 主窗口纵向布局：工具栏（固定高）、编辑区（权重 1，原位可替换）、状态栏；
//   · 子窗口叠放/锚点布局：图表填满 + 右下复位按钮 + 可穿透装饰标签。
// 应用只 import std; import mkui;，不直接接触 ImGui。
import std;
import mkui;

using namespace Mk::wg2;
namespace bk = Mk::wg2::backend;

namespace {

struct Chart {
	static constexpr auto id = Id("chart");
	Rect last{};
	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{Policy::Expanding, Policy::Expanding}; }
	void draw(const Rect& r) {
		last = r;
		const Vec2 origin = bk::GetCursorScreenPos();
		Canvas canvas = Canvas::window();
		canvas.rectFilled(Rect{origin.x, origin.y, r.w, r.h}, color(ColorSlot::ChildBg), 6.0f);
		canvas.rect(Rect{origin.x, origin.y, r.w, r.h}, color(ColorSlot::Border), 6.0f);
		const float mid = origin.y + r.h * 0.5f;
		canvas.line(Vec2{origin.x + 8.0f, mid}, Vec2{origin.x + r.w - 8.0f, mid},
			color(ColorSlot::CheckMark), 2.0f);
	}
	ChromeSlot chromeSlot{};
};

// 装饰标签：参与绘制与命中测试，但配置指针穿透后不抢下层交互
struct Decoration {
	static constexpr auto id = Id("decoration");
	std::string text = "装饰层（指针穿透）";
	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{Policy::Expanding, Policy::Expanding}; }
	void draw(const Rect& r) {
		const Vec2 origin = bk::GetCursorScreenPos();
		Canvas::window().text(Vec2{origin.x + r.w * 0.5f - 60.0f, origin.y + 12.0f},
			text, color(ColorSlot::TextDisabled, 0.8f));
	}
	ChromeSlot chromeSlot{};
};

using namespace Mk::ui;

namespace WorkbenchUI {
auto layout() {
	return row("toolbar"_id).children(label("title"_id, "窗口级布局"),
		spacer("gap"_id), button("run"_id, "运行"));
}
auto editor() {
	return column("editor"_id).children(label("hint"_id, "编辑区（权重 1，原位可替换）"),
		row("body"_id).children(label("nav"_id, ""), inputTextString("text"_id)));
}
auto status() { return label("status"_id, "就绪：工具栏 / 编辑区 / 状态栏 由窗口直接布局"); }
using View = decltype(layout())::View;
using EditorView = decltype(editor())::View;
using StatusView = decltype(status())::View;
}

struct Workbench {
	WorkbenchUI::View window;
	WorkbenchUI::EditorView editor;
	WorkbenchUI::StatusView status;

	explicit Workbench(Mk::window& w)
		: window(w.mountLayout(WorkbenchUI::layout())),
		  editor(w.mountLayout(WorkbenchUI::editor())),
		  status(w.mountLayout(WorkbenchUI::status())) {
		window["run"_id].onClick([] { std::println("[demo] run"); });
		setSizeOverrides(window.root(), {.fixedH = 48.0f});
		setSizeOverrides(status.root(), {.fixedH = 24.0f});
		editor["body"_id]["text"_id].name = "文本";
		setStretch(editor.root(), 1.0f);
		window.setLayout(ColumnLayout{.spacing = 8.0f});
		window.setPadding(Insets{16.0f, 12.0f, 16.0f, 12.0f});
	}
};

namespace ChartUI {
auto layout() { return component("chart"_id, [] { return Chart{}; }); }
auto reset() { return button("reset"_id, "复位"); }
auto decoration() { return component("decoration"_id, [] { return Decoration{}; }); }
using View = decltype(layout())::View;
using ResetView = decltype(reset())::View;
using DecorationView = decltype(decoration())::View;
}
struct ChartScreen {
	ChartUI::View window;
	ChartUI::ResetView reset;
	ChartUI::DecorationView decoration;

	explicit ChartScreen(Mk::window& w)
		: window(w.mountLayout(ChartUI::layout(), Placement::fill())),
		  reset(w.mountLayout(ChartUI::reset(), Placement::anchors(Axis::end(16.0f), Axis::end(12.0f)))),
		  decoration(w.mountLayout(ChartUI::decoration(), Placement::fill().withPointerPassthrough(true))) {
		window.onCloseRequest([] { return Mk::CloseAction::Hide; });
		reset.root().onClick([] { std::println("[demo] reset"); });
		setFixedSize(reset.root(), 96.0f, 32.0f);
		window.setLayout(AnchorLayout{});
		window.setPadding(Insets{12.0f, 12.0f, 12.0f, 12.0f});
	}
};
} // namespace

int main() {
	auto& engine = Mk::engine();
	engine.mainWindow().setThemeForMonitor(Theme::dark());
	auto main = engine.create<Workbench>("mkui window layout");
	auto chart = main.createChild<ChartScreen>("mkui overlay layout", Mk::Floating().size(520, 360).center());
	main.show();
	chart.show();
	return engine.run();
}
