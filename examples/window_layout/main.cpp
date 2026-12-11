// 窗口级布局示例（docs/wg2/window-layout-requirements.md §5 的目标写法）：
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

struct Workbench {
	using Toolbar = HBox<Id("toolbar"),
		Label<Id("title")>,
		Spacer<Id("gap")>,
		Button<Id("run")>>;
	using Editor = VBox<Id("editor"),
		Label<Id("hint")>,
		HBox<Id("body"), Label<Id("nav")>, InputTextString<Id("text")>>>;
	Toolbar toolbar;
	Editor editor;
	Label<Id("status")> status;
};

} // namespace

int main() {
	setDefaultTheme(scaledForMonitor(Theme::dark()));

	Mk::MainWindow<Mk::window> window("mkui window layout");
	if (!window.valid()) return 1;

	Workbench ui;
	ui.toolbar.at<Id("title")>().text = "窗口级布局";
	ui.toolbar.at<Id("run")>().label = "运行";
	ui.toolbar.at<Id("run")>().onClick = [] { std::println("[demo] run"); };
	sizeOf(ui.toolbar).fixedH = 48.0f;
	sizeOf(ui.status).fixedH = 24.0f;
	ui.status.text = "就绪：工具栏 / 编辑区 / 状态栏 由窗口直接布局";
	ui.editor.at<Id("hint")>().text = "编辑区（权重 1，原位可替换）";
	ui.editor.at<Id("body")>().child<1>().name = "文本";

	setStretch(ui.editor, 1.0f);

	window.setLayout(ColumnLayout{.spacing = 8.0f});
	window.setPadding(Insets{16.0f, 12.0f, 16.0f, 12.0f});
	window.addWidget(ui.toolbar);
	window.setCentralWidget(ui.editor);   // 中央项：后续可用同接口原位替换
	window.addWidget(ui.status);

	// —— 叠放 + 锚点示例：图表填满、复位按钮右下、装饰标签指针穿透 ——
	Mk::window overlay("mkui overlay layout", 520, 360);
	if (overlay.valid()) {
		overlay.setLayout(AnchorLayout{});
		overlay.setPadding(Insets{12.0f, 12.0f, 12.0f, 12.0f});
		Chart chart;
		Button<Id("reset")> reset;
		reset.label = "复位";
		reset.onClick = [] { std::println("[demo] reset"); };
		setFixedSize(reset, 96.0f, 32.0f);
		Decoration decoration;

		overlay.addWidget(chart, Placement::fill());
		overlay.addWidget(reset, Placement::anchors(Axis::end(16.0f), Axis::start(12.0f)));
		overlay.addWidget(decoration, Placement::fill().withPointerPassthrough(true));
		window.mountChild(overlay);
	}

	window.run();
	return 0;
}