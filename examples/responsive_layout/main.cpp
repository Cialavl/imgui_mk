// 在同一棵控件树上切换方向与密度，拖动边框时保留草稿和焦点。
import std;
import mkui;

using namespace Mk::ui;

namespace {
struct Preview {
	static constexpr auto id = Id("preview");
	ChromeSlot chromeSlot{};
	Size hint(const Size& available) const { return {available.w, 6 * metrics::fontSize()}; }
	void draw(const Rect& bounds) {
		const auto p = metrics::cursorScreenPos();
		const float em = metrics::fontSize();
		auto canvas = Canvas::window();
		canvas.rectFilled({p.x, p.y, bounds.w, bounds.h}, color(ColorSlot::ChildBg), 8);
		const float inset = .7f * em;
		auto caption = [&](std::string_view key, std::string_view text, float x) {
			const auto size = metrics::textSize(text);
			const Rect box{x, p.y + inset, size.x, size.y};
			canvas.text({box.x, box.y}, text, color(ColorSlot::Text));
			reportLayoutPart(key, box, {.requireUnclipped = true, .checkOverlap = true});
		};
		caption("title", "清晨旁白", p.x + inset);
		caption("duration", "00:18", p.x + bounds.w - inset - metrics::textSize("00:18").x);

		const Rect wave{p.x + inset, p.y + 2.2f * em, bounds.w - 2 * inset, bounds.h - 2.9f * em};
		if (wave.w <= 0 || wave.h <= 0) return;
		const float mid = wave.y + wave.h / 2;
		for (float dx = 1; dx < wave.w; dx += 4) {
			const float t = dx / wave.w;
			const float amplitude = .05f + .42f * std::abs(std::sin(12*t) * std::cos(42*t));
			const float y = wave.h * amplitude;
			canvas.line({wave.x + dx, mid - y}, {wave.x + dx, mid + y}, color(ColorSlot::CheckMark), 2);
		}
		reportLayoutPart("wave", wave, {.requireUnclipped = true, .checkOverlap = true});
	}
};

using Details = VBox<"fields", Label<"heading">, InputTextString<"draft">,
	Label<"source">, TextWrapped<"hint">, Spacer<"space">,
	HBox<"actions", Button<"keep">, Button<"restore">>>;

struct Editor {
	static constexpr auto id = Id("editor");
	ChromeSlot chromeSlot{};
	VBox<"stack", Preview, Card<"card", Details>> stack;
	LayoutCandidate full, compact, compactMinimum, minimal;
	std::string saved = "清晨的第一段旁白";
	bool horizontal{};
	std::string_view mode;

	void visitChildren(auto visit) { visit(stack); }
	Size hint(const Size& available) const { return {available.w, 14 * metrics::fontSize()}; }

	// 装配后才保存借用关系，候选方案与控件一起销毁。
	void init() {
		stack.marginX = 0; stack.marginY = 0; stack.spacing = 12;
		auto& preview = stack.at<"preview">();
		auto& card = stack.at<"card">();
		setSizeOverrides(preview, {.minWEm = 14, .minHEm = 4, .maxHEm = 9,
			.prefHEm = 6, .shrinkPriority = 1});
		auto& fields = card.child;
		card.marginX = 0; card.marginY = 0;
		fields.marginX = 0; fields.marginY = 0;
		fields["heading"_id].text = "编辑台词";
		fields["draft"_id].setText(saved);
		fields["source"_id].text = "单声道   /   48 kHz";
		fields["hint"_id].text = "缩小窗口可隐藏说明和音频参数。记下的草稿只在本次运行中有效。";
		setStretch(fields["space"_id], 1);
		auto& actions = fields["actions"_id];
		actions.marginX = 0; actions.marginY = 0;
		auto& keep = actions["keep"_id];
		auto& restore = actions["restore"_id];
		keep.label = "记下草稿";
		restore.label = "恢复草稿";
		keep.onClick([this] { saved = stack.at<"card">().child["draft"_id].c_str(); });
		restore.onClick([this] { stack.at<"card">().child["draft"_id].setText(saved); });
		setWarnOnCompression(keep);
		setWarnOnCompression(restore);
		setRequireFullText(fields["heading"_id]);

		auto configure = [&](LayoutCandidate& plan, bool source, bool hint, float gap) {
			plan.setVisible(fields["source"_id], source);
			plan.setVisible(fields["hint"_id], hint);
			plan.setLength(fields.spacing, gap);
			plan.setLength(card.paddingY, gap);
			plan.updateSizeOverrides(actions, [](auto& size) { size.minHEm = 1.6f; });
		};
		configure(full, true, true, 16);
		configure(compact, true, false, 8);
		configure(minimal, false, false, 4);
		// 紧凑档只在试排时把波形固定到下限。正式方案仍允许它在 4–9 em 间伸缩。
		compactMinimum = compact;
		compactMinimum.updateSizeOverrides(preview, [](auto& size) { size.fixedHEm = size.minHEm; });
	}

	void draw(const Rect& area) {
		auto& preview = stack.at<"preview">();
		auto& card = stack.at<"card">();
		const float em = metrics::fontSize();
		const auto split = responsiveSplit(area, preview, card, {
			.gap = stack.spacing, .firstFraction = .49f, .secondMinimum = {15 * em, 5 * em + 20}});
		horizontal = split.horizontal;
		const auto fits = [&](const LayoutCandidate& plan) {
			if (horizontal) return plan.measureAtWidth(card, split.second.w).h <= split.second.h;
			return plan.measureAtWidth(stack, area.w).h <= area.h;
		};
		// 只提交一次，试算不会让仍可见的输入框丢失焦点。
		if (fits(full)) { full.apply(); mode = "完整"; }
		else if (fits(compactMinimum)) { compact.apply(); mode = "紧凑"; }
		else { minimal.apply(); mode = "精简"; }
		if (horizontal) {
			Mk::wg2::layout(preview, split.first);
			Mk::wg2::layout(card, split.second);
		} else {
			// 复用编辑器的标识作用域，切换方向时输入框的父级标识不变。
			stack.draw(area);
		}
	}
};

struct Studio {
	static constexpr auto title = "MKUI  /  响应式布局";
	Mk::View<Studio> window;
	LayoutToken diagnostics;

	auto layout() {
		return column("root"_id).margin(14).spacing(10).children(
			row("bar"_id).margin(0).children(label("title"_id, "旁白工作台"),
				spacer("gap"_id), button("outline"_id, "显示轮廓")),
			customWidget("editor"_id, [] { return Editor{}; }),
			label("status"_id, ""));
	}

	void observe(bool outline) {
		diagnostics = window.host().onLayoutIssue([this](const LayoutFrame& frame) {
			auto& editor = window["editor"_id];
			const auto warnings = std::ranges::count_if(frame.issues, [](const auto& i) {
				return i.severity() == LayoutSeverity::Warning;
			});
			window["status"_id].text = std::format("{} / {}    警告 {}    错误 {}",
				editor.horizontal ? "左右" : "上下", editor.mode, warnings, frame.issues.size() - warnings);
		}, outline);
	}

	void init() {
		window.host().setScalePolicy({});
		window.onFrame([this] {
			// 上下分栏时给波形、精简表单和两条工具行留出空间。
			const auto padding = metrics::windowPadding();
			const float em = metrics::fontSize();
			const Mk::ClientPixels minimum{
				int(std::ceil(15 * em + 28 + 2 * padding.x)),
				int(std::ceil(10 * em + 80 + 2 * padding.y + metrics::frameHeight()))};
			if (window.host().minimumClientSize() != minimum)
				window.host().setMinimumClientSize(minimum);
		});
		auto& editor = window["editor"_id];
		editor.init();
		setStretch(editor, 1);
		setStretch(window["bar"_id]["gap"_id], 1);
		window["bar"_id]["outline"_id].onClick([this, outline = false]() mutable {
			outline = !outline;
			window["bar"_id]["outline"_id].label = outline ? "隐藏轮廓" : "显示轮廓";
			observe(outline);
		});
		observe(false);
	}
};
}

int main() {
	Mk::Window<Studio> app(Mk::Floating{}.size(1060, 560));
	app.show();
	return Mk::engine().run();
}
