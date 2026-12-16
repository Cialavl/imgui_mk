module mkui_gallery:content;
import std;
import mkui;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto headingLayout() {
	using namespace Mk::ui;
	return column("headCol"_id)
		.spacing(4)
		.children(label("headTitle"_id, ""),
				  colored("headDescColor"_id, textWrapped("headDesc"_id)),
				  rule("headRule"_id));
}

struct Heading {
	static constexpr auto id = ui::Id("head");
	decltype(Mk::ui::part(headingLayout())) root{headingLayout()};
	ui::ChromeSlot chromeSlot{};

	void bind(const char* title, const char* description) {
		root["headTitle"_id].text = title;
		root["headDescColor"_id]["headDesc"_id].text = description;
	}

	void draw(const ui::Rect& bounds) {
		root["headDescColor"_id].color = ui::backend::GetStyleColorVec4(ui::ColorSlot::TextDisabled);
		ui::layout(root, bounds);
	}
};

inline auto codeLayout() {
	using namespace Mk::ui;
	return column("codeCol"_id)
		.children(
			row("copyRow"_id).children(spacer("grow"_id), smallButton("copyBtn"_id)),
			childRegion("codeRegion"_id));
}

struct CodeBlock {
	static constexpr auto id = ui::Id("code");
	decltype(Mk::ui::part(codeLayout())) root{codeLayout()};
	ui::ChromeSlot chromeSlot{};
	std::string_view code;

	struct Line {
		std::string number;
		std::size_t begin, end;
	};

	std::vector<Line> lines;
	double copiedUntil{};

	void bind(std::string_view source) {
		code = source;
		lines.clear();
		for (std::size_t begin = 0;;) {
			auto end = code.find('\n', begin);
			lines.push_back({std::format("{:4}  ", lines.size() + 1), begin, std::min(end, code.size())});
			if (end == std::string_view::npos)
				break;
			begin = end + 1;
		}
		auto& copy = root["copyRow"_id]["copyBtn"_id];
		copy.label = "Copy";
		copy.onClick = [this] {
			ui::setClipboard(std::string(code));
			copiedUntil = ui::metrics::time() + 1;
			ui::requestFrame();
		};
		auto& region = root["codeRegion"_id];
		region.idname = "code_wg2";
		region.border = true;
		region.flags = ui::winflags::HorizontalScrollbar;
		region.body = [this](const ui::Vec2&) {
			const auto color = ui::backend::GetStyleColorU32(ui::ColorSlot::TextDisabled);
			for (const auto& [number, begin, end] : lines) {
				ui::backend::PushStyleColor(ui::ColorSlot::Text, color);
				ui::backend::TextRaw(number);
				ui::backend::PopStyleColor();
				ui::backend::SameLine();
				ui::backend::TextUnformattedRange(code, begin, end);
			}
		};
	}

	static ui::Vec2 padding() {
		const float em = ui::metrics::fontSize();
		return {0.55f * em, 0.75f * em};
	}

	float lineArea() const {
		return static_cast<float>(lines.size()) * ui::metrics::lineHeight() + padding().y * 2;
	}

	ui::Size hint(const ui::Size& available) const {
		return {available.w, ui::metrics::frameHeight() + ui::metrics::itemSpacing().y + lineArea()};
	}

	void draw(const ui::Rect& bounds) {
		const bool copied = ui::metrics::time() < copiedUntil;
		root["copyRow"_id]["copyBtn"_id].label = copied ? "已复制" : "Copy";
		if (copied)
			ui::requestFrame();
		auto& region = root["codeRegion"_id];
		region.padding = padding();
		region.height = lineArea();
		ui::FontScope font(ui::monoFont());
		ui::layout(root, bounds);
	}
};

// 把页面的实际根绑定到可滚动区域。测量和绘制都使用页面的自然高度。
struct DemoRegion {
	static constexpr auto id = ui::Id("demo");
	ui::ChildRegion<"demoRegion"> root;
	ui::ChromeSlot chromeSlot{};
	std::function<ui::Size(const ui::Size&)> measure;

	template <class W> void bind(W& content) {
		root.idname = "page_demo_scroll";
		root.padding = {0, 0};
		measure = [&content](const ui::Size& available) { return content.hint(available); };
		root.body = [&content](const ui::Vec2& pos) {
			const float width = std::max(0.f, ui::metrics::availRegion().x);
			const auto size = content.hint({width, 0});
			ui::layout(content, {pos.x, pos.y, width, size.h});
		};
	}

	ui::Size hint(const ui::Size& available) const {
		return {available.w, measure({std::max(0.f, available.w), 0}).h + 6};
	}
};

inline auto frameLayout() {
	using namespace Mk::ui;
	return column("page"_id).margin(0).spacing(8).children(
		customWidget("head"_id, [] { return Heading{}; }),
		customWidget("demo"_id, [] { return DemoRegion{}; }),
		separatorText("codeTitle"_id),
		customWidget("code"_id, [] { return CodeBlock{}; }));
}

struct PageFrame {
	decltype(Mk::ui::part(frameLayout())) root{frameLayout()};
	ui::ChildRegion<"pageRegion"> region;

	template <class Visitor> void visitChildren(Visitor visit) {
		visit(root);
		visit(region);
	}

	void unbind() noexcept {
		region.body = nullptr;
		auto& demo = root["demo"_id];
		demo.measure = nullptr;
		demo.root.body = nullptr;
		auto& code = root["code"_id].root;
		code["copyRow"_id]["copyBtn"_id].onClick = nullptr;
		code["codeRegion"_id].body = nullptr;
	}

	template <class Content> void bind(Content& content) {
		root["head"_id].bind(Content::title, Content::desc);
		root["demo"_id].bind(content.root);
		root["codeTitle"_id].name = "Code";
		root["code"_id].bind(Content::code);
		// 每页保留独立滚动位置，翻页时不复用另一页的焦点和偏移。
		region.idname = std::string("page_body##") + Content::title;
		region.padding = {12, 8};
		region.body = [this](const ui::Vec2& pos) {
			const auto available = ui::metrics::availRegion();
			const float visible = ui::backend::MainViewportPos().x + ui::backend::MainViewportSize().x -
								  ui::backend::GetCursorScreenPos().x -
								  ui::backend::Style().windowPadding.x;
			const float width = std::max(0.f, std::min(available.x, visible));
			const float height = root.hint({width, 0}).h;
			ui::layout(root, {pos.x, pos.y, width, height > 1 ? height : available.y});
		};
	}

	void draw(const ui::Rect& bounds) {
		if (bounds.w > 1 && bounds.h > 1)
			region.draw(bounds);
	}
};
} // namespace gallery
