// 窗口级布局示例（见 docs/mkui-design.md#layout）
//   · 主窗口纵向布局：工具栏（固定高）、编辑区（权重 1）、状态栏；
//   · 子窗口叠放布局：图表填满 + 装饰标签。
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
	return column("editor"_id).children(label("hint"_id, "编辑区（权重 1）"),
		row("body"_id).children(label("nav"_id, ""), inputTextString("text"_id)));
}
auto status() { return label("status"_id, "就绪：工具栏 / 编辑区 / 状态栏 共用一个根"); }
}

struct Workbench {
	static constexpr auto title = "窗口布局";
	Mk::View<Workbench> window;

	auto layout() {
		return column("root"_id).margin(12).spacing(8).children(
			WorkbenchUI::layout(), WorkbenchUI::editor(), WorkbenchUI::status());
	}

	void init() {
		auto& bar = window["toolbar"_id];
		bar["run"_id].onClick([this] { window["status"_id].text = "正在运行"; });
		setSizeOverrides(bar, {.fixedH = 48.0f});
		setSizeOverrides(window["status"_id], {.fixedH = 24.0f});
		window["editor"_id]["body"_id]["text"_id].name = "文本";
		setStretch(window["editor"_id], 1.0f);
	}
};

struct ChartScreen {
	static constexpr auto title = "图表叠放";
	Mk::View<ChartScreen> window;

	auto layout() {
		return column("root"_id).children(
			overlay("chartArea"_id).children(
				customWidget("chart"_id, [] { return Chart{}; }),
				customWidget("decoration"_id, [] { return Decoration{}; })),
			button("reset"_id, "复位"));
	}

	void init() {
		window.onCloseRequest([] { return Mk::CloseAction::Hide; });
		window["reset"_id].onClick([] { std::println("[demo] reset"); });
		setFixedSize(window["reset"_id], 96.0f, 32.0f);
		setStretch(window["chartArea"_id], 1.0f);
	}
};
} // namespace

int main() {
	Mk::engine().mainWindow().setThemeForMonitor(Theme::dark());
	Mk::Window<Workbench> app;
	Mk::Window<ChartScreen> chart(app, Mk::Floating().size(520, 360).center());
	app.show();
	chart.show();
	return Mk::engine().run();
}
