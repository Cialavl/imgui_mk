module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第二层 · HBox：列排布不溢出、收缩、hint 聚合

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Layout, HBoxPlacesChildrenAndNeverOverflowsRightEdge) {
	Harness h;
	HBox<Id("row"), RectProbe<Id("a")>, RectProbe<Id("b")>, RectProbe<Id("c")>> row;
	row.marginX = 0.0f;
	row.marginY = 0.0f;
	row.spacing = 10.0f;
	row.at<Id("a")>().w = 20.0f;
	row.at<Id("b")>().w = 30.0f;
	row.at<Id("c")>().w = 40.0f;

	h.inFrame([&] {
		// 宽度正好等于 hint 合计：20 + 30 + 40 + 2*10 = 110（多给会被 canGrow 均分，断言就不精确了）
		layout(row, Rect{0.0f, 0.0f, 110.0f, 30.0f});
		EXPECT_FLOAT_EQ(row.at<Id("a")>().last.x, 0.0f);
		EXPECT_FLOAT_EQ(row.at<Id("b")>().last.x, 30.0f);
		EXPECT_FLOAT_EQ(row.at<Id("c")>().last.x, 70.0f);
		// 回归：末列右缘 == 矩形右缘（早前会多推 (n-1)*spacing 而溢出）
		EXPECT_FLOAT_EQ(row.at<Id("c")>().last.x + row.at<Id("c")>().last.w, 110.0f);
	});
}

TEST(Wg2Layout, HBoxShrinksWhenHintsExceedRoom) {
	Harness h;
	HBox<Id("row"), RectProbe<Id("a")>, RectProbe<Id("b")>> row;
	row.marginX = 0.0f;
	row.marginY = 0.0f;
	row.spacing = 0.0f;
	row.at<Id("a")>().w = 100.0f;
	row.at<Id("b")>().w = 100.0f;

	h.inFrame([&] {
		layout(row, Rect{0.0f, 0.0f, 100.0f, 30.0f});
		EXPECT_NEAR(row.at<Id("a")>().last.w, 50.0f, 0.5f);
		EXPECT_NEAR(row.at<Id("b")>().last.w, 50.0f, 0.5f);
		EXPECT_FLOAT_EQ(row.at<Id("b")>().last.x + row.at<Id("b")>().last.w, 100.0f);
	});
}

TEST(Wg2Layout, HBoxHintAggregatesVisibleChildren) {
	HBox<Id("row"), RectProbe<Id("a")>, RectProbe<Id("b")>> row;
	row.spacing = 8.0f;
	row.marginX = 0.0f;
	row.marginY = 0.0f;
	row.at<Id("a")>().w = 10.0f;
	row.at<Id("a")>().h = 20.0f;
	row.at<Id("b")>().w = 30.0f;
	row.at<Id("b")>().h = 40.0f;

	Harness h;
	h.inFrame([&] {
		const Size s = row.hint(Size{100.0f, 100.0f});
		EXPECT_FLOAT_EQ(s.w, 48.0f);   // 10 + 8 + 30
		EXPECT_FLOAT_EQ(s.h, 40.0f);
	});
}

TEST(Wg2Layout, CompressedButtonsRespectTracksAndRecover) {
	Harness h;
	HBox<"row", Button<"left">, Button<"right">> row;
	row.marginX = 0.f; row.marginY = 0.f; row.spacing = 0.f;
	auto& left = row.at<"left">();
	auto& right = row.at<"right">();
	left.label = "Natural button"; right.label = "Natural button";
	int a{}, b{};
	left.onClick = [&] { ++a; };
	right.onClick = [&] { ++b; };
	float n{}, height{};
	h.inFrame([&] { n = hintOf(left, {}).w; height = hintOf(left, {}).h; });
	Rect bounds{20, 20, 3*n, height};
	auto draw = [&] { layout(row, bounds); };
	for (float k : {3.f, 2.f, 1.5f, 3.f}) {
		bounds.w = k*n;
		h.inFrame(draw);
		const auto r = itemStateOf(left).rect;
		EXPECT_NEAR(r.w, std::min(n, bounds.w/2), .1f);
		EXPECT_NEAR(itemStateOf(right).rect.x, r.x + bounds.w/2, .1f);
		if (k == 1.5f) h.click(r.x + .875f*n, r.y + height/2, draw);
	}
	EXPECT_EQ(a, 0);
	EXPECT_EQ(b, 1);
	for (auto empty : {Rect{20,20,0,height}, Rect{20,20,3*n,0}}) {
		bounds = empty;
		h.inFrame(draw);
		EXPECT_FALSE(itemStateOf(left).visible);
		EXPECT_FALSE(itemStateOf(right).visible);
		h.click(25, 25, draw);
	}
	EXPECT_EQ(a, 0);
	EXPECT_EQ(b, 1);
}

TEST(Wg2Layout, ShrinkPriorityDeficitAndVisibility) {
	Harness h;
	HBox<"row", RectProbe<"wave">, RectProbe<"editor">, RectProbe<"actions">> row;
	row.marginX = 0.f; row.marginY = 0.f; row.spacing = 0.f;
	auto& wave = row.at<"wave">();
	auto& editor = row.at<"editor">();
	auto& actions = row.at<"actions">();
	wave.w = 100; editor.w = 80; actions.w = 60;
	setMinSize(wave, 50, 0);
	setMinSize(editor, 60, 0);
	setMinSize(actions, 60, 0);
	setShrinkPriority(wave, 1);
	auto check = [&](float width, float x, float y, float missing) {
		h.layoutFrame(row, {10,10,width,30});
		EXPECT_FLOAT_EQ(wave.last.w, x);
		EXPECT_FLOAT_EQ(editor.last.w, y);
		EXPECT_FLOAT_EQ(actions.last.w, 60);
		EXPECT_FLOAT_EQ(row.mainAxisDeficit(), missing);
	};
	check(210, 70, 80, 0);
	check(180, 50, 70, 0);
	check(160, 50, 60, 10);
	check(160, 50, 60, 10);
	check(240, 100, 80, 0);
	setVisible(editor, false);
	row.marginX = 3; row.spacing = 4;
	check(100, 50, 80, 20);
}

TEST(Wg2Layout, VerticalPriorityAndNaturalHeight) {
	Harness h;
	VBox<"col", Button<"a">, Button<"b">> col;
	col.marginX = 0; col.marginY = 0; col.spacing = 0;
	auto& a = col.at<"a">();
	auto& b = col.at<"b">();
	setShrinkPriority(a, 2);
	h.inFrame([&] {
		const float height = hintOf(a, {}).h;
		layout(col, {10,10,150,1.5f*height});
		EXPECT_NEAR(itemStateOf(a).rect.h, .5f*height, .01f);
		EXPECT_NEAR(itemStateOf(b).rect.h, height, .01f);
	});
}

TEST(Wg2Layout, ResponsiveSplitUsesActualWidthAndIndependentHeight) {
	Harness h;
	RectProbe<"left"> a;
	RectProbe<"right"> b;
	setMinSize(a, 100, 40);
	setMinSize(b, 80, 30);
	h.inFrame([&] {
		for (float width : {189.f,190.f,191.f,190.f,189.f}) {
			for (float height : {35.f, 300.f}) {
				auto result = responsiveSplit({10,20,width,height}, a,b, {.gap=10});
				EXPECT_EQ(result.horizontal, width >= 190);
				EXPECT_EQ(result.deficit.h > 0, height == 35);
				EXPECT_FLOAT_EQ(result.second.x + result.second.w, 10 + width);
				EXPECT_FLOAT_EQ(result.second.y + result.second.h, 20 + height);
				EXPECT_FLOAT_EQ(result.first.w, width >= 190 ? 100 : width);
			}
		}
		EXPECT_EQ(a.drawCount + b.drawCount, 0);
	});
}

namespace {
struct OverdrawProbe {
	static constexpr auto id = Id("overdraw");
	Size hint(const Size&) const { return {100, 24}; }
	void draw(const Rect& r) {
		auto p = backend::GetCursorScreenPos();
		Rect bounds{p.x,p.y,r.w+12,r.h};
		reportLayoutItem(bounds, bounds);
	}
	ChromeSlot chromeSlot{};
};
}

TEST(Wg2Layout, DiagnosticsLocateOverflowAndIgnoreUnknownAndOverlay) {
	Harness h;
	HBox<"row", OverdrawProbe, Button<"action">, RectProbe<"canvas">> row;
	row.marginX = 0; row.marginY = 0; row.spacing = 0;
	row.at<"action">().label = "Action";
	row.at<"canvas">().w = 50;
	auto capture = [&](auto& group, bool outline) {
		detail::LayoutTrace trace;
		h.inFrame([&] {
			detail::TraceScope scope(&trace);
			layout(group, {10,20,210,24});
			trace.finish(outline);
		});
		return std::move(trace.frame);
	};
	auto frame = capture(row, true);
	ASSERT_EQ(frame.records.size(), 4u);
	EXPECT_EQ(frame.records[1].path, "/row/overdraw");
	EXPECT_EQ(frame.records[2].path, "/row/action");
	EXPECT_TRUE(frame.records[2].hit);
	EXPECT_FALSE(frame.records[0].submitted);
	EXPECT_FALSE(frame.records[3].submitted);
	ASSERT_EQ(frame.issues.size(), 2u);
	EXPECT_EQ(frame.issues[0].kind, LayoutIssueKind::Overflow);
	EXPECT_FLOAT_EQ(frame.issues[0].excess.w, 12);
	EXPECT_EQ(frame.issues[1].kind, LayoutIssueKind::HitConflict);
	EXPECT_EQ(frame.issues[1].node, 2u);
	EXPECT_EQ(frame.issues[1].sibling, 1u);
	setVisible(row.at<"overdraw">(), false);
	frame = capture(row, false);
	EXPECT_TRUE(frame.issues.empty());
	EXPECT_EQ(frame.records.size(), 3u);
	Overlay<"layers", Button<"one">, Button<"two">> overlay;
	overlay.marginX = 0; overlay.marginY = 0;
	EXPECT_TRUE(capture(overlay, false).issues.empty());
}

TEST(Wg2Layout, DiagnosticsDistinguishTextAndMissingSpace) {
	Harness h;
	HBox<"row", Label<"name">, Label<"path">> row;
	row.marginX = 0; row.marginY = 0; row.spacing = 0;
	row.at<"name">().text = "Required label";
	row.at<"path">().text = "Optional path";
	setSizeOverrides(row.at<"name">(), {.minW=40, .requireFullText=true});
	setMinSize(row.at<"path">(), 40, 0);
	for (int n = 0; n < 2; ++n) {
		detail::LayoutTrace trace;
		h.inFrame([&] {
			detail::TraceScope scope(&trace);
			layout(row, {10,20,70,24});
			trace.finish(false);
		});
		ASSERT_EQ(trace.frame.issues.size(), 2u);
		EXPECT_EQ(trace.frame.issues[0].kind, LayoutIssueKind::MinimumExceeded);
		EXPECT_FLOAT_EQ(trace.frame.issues[0].excess.w, 10);
		EXPECT_EQ(trace.frame.issues[1].kind, LayoutIssueKind::TextTruncated);
		EXPECT_EQ(trace.frame.issues[1].node, 1u);
		EXPECT_FLOAT_EQ(trace.frame.records[2].clip.w, 30);
	}
}

TEST(Wg2Layout, ResponsiveSplitKeepsEditingIdentity) {
	Harness h;
	InputText<"editor"> input;
	Button<"go"> action{"Go"};
	float width = 300;
	auto draw = [&] {
		const auto split = responsiveSplit({20,20,width,90}, input,action,
			{.gap=10, .firstMinimum={180,25}, .secondMinimum={110,25}});
		layout(input, split.first);
		layout(action, split.second);
	};
	h.inFrame(draw);
	auto r = itemStateOf(input).rect;
	const auto id = itemStateOf(input).id;
	h.click(r.x + 15, r.y + 10, draw);
	h.typeText("abc");
	for (float next : {299.f, 300.f, 301.f, 299.f, 301.f}) {
		width = next;
		h.inFrame(draw);
		EXPECT_EQ(itemStateOf(input).id, id);
		EXPECT_TRUE(hasFocus(input));
		EXPECT_STREQ(input.c_str(), "abc");
	}
}

TEST(Wg2Layout, CardClipsFixedButtonAtAncestorAndRestoresPaddingHit) {
	Harness h;
	Card<"card", HBox<"row", Button<"ok">>> card;
	card.marginX = 0; card.marginY = 0;
	card.paddingX = 4; card.paddingY = 4;
	card.child.marginX = 0; card.child.marginY = 0;
	auto& button = card.child.at<"ok">();
	button.label = "OK";
	int clicked{};
	button.onClick = [&] { ++clicked; };
	setFixedSize(button, 120, 36);
	setPrefSize(card, 128, 44);
	Rect rect{20,20,80,44};
	auto draw = [&] { layout(card, rect); };
	detail::LayoutTrace trace;
	h.inFrame([&] {
		detail::TraceScope scope(&trace);
		draw();
		trace.finish(false);
	});
	ASSERT_EQ(trace.frame.records.size(), 3u);
	auto& node = trace.frame.records.back();
	EXPECT_EQ(node.path, "/card/row/ok");
	ASSERT_TRUE(node.hit);
	EXPECT_FLOAT_EQ(node.hit->w, 72);
	EXPECT_FLOAT_EQ(node.hit->h, 36);
	ASSERT_EQ(trace.frame.issues.size(), 1u);
	EXPECT_FLOAT_EQ(trace.frame.issues.front().excess.w, 48);
	h.click(130,35,draw);
	EXPECT_EQ(clicked, 0);
	rect.w = 128;
	h.click(130,35,draw);
	EXPECT_EQ(clicked, 1);
}

TEST(Wg2Layout, WindowPreferredTrackOnlyShrinksAndReportsDeficit) {
	Harness h;
	detail::WindowLayoutEngine engine;
	engine.setRowLayout(0);
	engine.setPadding({0,0,0,0});
	Button<"one"> button{"A"};
	setSizeOverrides(button, {.minW=50, .prefW=90});
	engine.mount(BorrowedWidget::of(button));
	for (float width : {120.f, 65.f, 45.f, 120.f}) {
		detail::LayoutTrace trace;
		h.inFrame([&] {
			detail::TraceScope scope(&trace);
			engine.draw({20,20,width,30});
			trace.finish(false);
		});
		ASSERT_EQ(trace.frame.records.size(), 2u);
		EXPECT_FLOAT_EQ(trace.frame.records.back().allocated.w, std::clamp(width, 50.f, 90.f));
		if (width < 50) {
			ASSERT_EQ(trace.frame.issues.size(), 1u);
			EXPECT_EQ(trace.frame.issues.front().node, 0u);
			EXPECT_FLOAT_EQ(trace.frame.issues.front().excess.w, 5);
		} else EXPECT_TRUE(trace.frame.issues.empty());
	}
}

TEST(Wg2Layout, ResponsiveSplitRemeasuresWrappedTextAtAssignedWidth) {
	Harness h;
	RectProbe<"list"> list;
	TextWrapped<"detail"> detail;
	setMinSize(list, 100, 0);
	setMinSize(detail, 80, 0);
	auto measure = [&](float width) {
		return responsiveSplit({0,0,width,300}, list, detail, {.gap=10});
	};
	detail.text = "A";
	h.inFrame([&] {
		const auto shortText = measure(190);
		detail.text = "An example of a description which needs several lines to fit the detail panel.";
		const auto narrow = measure(190);
		const auto stacked = measure(189);
		EXPECT_TRUE(narrow.horizontal);
		EXPECT_FALSE(stacked.horizontal);
		EXPECT_FLOAT_EQ(narrow.secondHint.w, 80);
		EXPECT_FLOAT_EQ(stacked.secondHint.w, 189);
		EXPECT_GT(narrow.secondHint.h, shortText.secondHint.h);
		EXPECT_GT(narrow.secondHint.h, stacked.secondHint.h);
		EXPECT_FLOAT_EQ(measure(190).secondHint.h, narrow.secondHint.h);
		EXPECT_EQ(list.drawCount, 0);
	});
}

TEST(Wg2Layout, DiagnosticsDoNotReuseSubmittedBoundsOnReplay) {
	Harness h;
	Label<"caption"> label;
	label.text = "A private caption";
	Button<"preceding"> button{"Go"};
	for (int pass = 0; pass < 3; ++pass) {
		if (pass == 2) label.text = "New text";
		detail::LayoutTrace trace;
		h.inFrame([&] {
			detail::TraceScope scope(&trace);
			layout(button, {10,10,80,30});
			layout(label, {20,60,180,30});
			trace.finish(pass == 1);
		});
		ASSERT_EQ(trace.frame.records.size(), 2u);
		const auto& caption = trace.frame.records.back();
		EXPECT_EQ(caption.path, "/caption");
		EXPECT_EQ(caption.replayed, pass == 1);
		EXPECT_EQ(caption.submitted.has_value(), pass != 1);
		EXPECT_FALSE(caption.hit);
		EXPECT_TRUE(trace.frame.issues.empty());
	}
}

namespace {
template<class W>
LayoutFrame captureLayout(Harness& h, W& w, Rect bounds) {
	detail::LayoutTrace trace;
	h.inFrame([&] {
		detail::TraceScope scope(&trace);
		layout(w, bounds);
		trace.finish(false);
	});
	return std::move(trace.frame);
}

struct PartProbe {
	static constexpr auto id = Id("paint");
	ChromeSlot chromeSlot{};
	bool overlap = true;
	Size hint(const Size&) const { return {120, 40}; }
	void draw(const Rect&) {
		auto p = backend::GetCursorScreenPos();
		const Rect title{p.x, p.y, 50, 18};
		const Rect badge{p.x + (overlap ? 40 : 55), p.y, 30, 18};
		reportLayoutPart("title", title, {.hit = title, .measured = Size{60, 18},
			.requireFullText = true, .checkOverlap = true});
		reportLayoutPart("badge", badge, {.hit = badge, .checkOverlap = true});
		reportLayoutPart("shadow", title, {.hit = title, .checkOverlap = true, .allowOverlap = true});
		auto canvas = Canvas::window();
		canvas.pushClip({p.x, p.y, 90, 40});
		reportLayoutPart("value", {p.x + 80, p.y + 20, 30, 16}, {.requireUnclipped = true});
		canvas.popClip();
		reportLayoutPart("edge", {p.x + 110, p.y + 20, 14, 16});
	}
};
}

TEST(Wg2Layout, PreferredActionCompressionIsOptionalAndIndependentOfDeficit) {
	Harness h;
	VBox<"panel", RectProbe<"fixed">, RectProbe<"info">, HBox<"actions", Button<"play">>> panel;
	panel.marginX = 0; panel.marginY = 0; panel.spacing = 0;
	setFixedHeight(panel.at<"fixed">(), 32);
	auto& actions = panel.at<"actions">();
	actions.marginX = 0; actions.marginY = 0;
	auto& play = actions.at<"play">();
	play.label = "Play";
	float natural{};
	h.inFrame([&] { natural = hintOf(play, {}).h; });
	panel.at<"info">().h = natural;
	const Rect tight{20, 20, 300, 32 + natural};
	EXPECT_TRUE(captureLayout(h, panel, tight).issues.empty());
	setWarnOnCompression(play);
	const auto frame = captureLayout(h, panel, tight);
	EXPECT_FLOAT_EQ(panel.mainAxisDeficit(), 0);
	ASSERT_EQ(frame.issues.size(), 1u);
	const auto& issue = frame.issues.front();
	EXPECT_EQ(issue.kind, LayoutIssueKind::CompressedBelowHint);
	EXPECT_EQ(issue.severity(), LayoutSeverity::Warning);
	EXPECT_NEAR(issue.excess.h, natural / 2, .01f);
	const auto& record = frame.records.at(issue.node);
	EXPECT_EQ(record.path, "/panel/actions/play");
	ASSERT_TRUE(record.hit);
	EXPECT_NEAR(record.hit->h, natural / 2, .5f);
	EXPECT_TRUE(captureLayout(h, panel, {20,20,300,32 + natural * 2}).issues.empty());
	setRequireFullText(play);
	const auto strict = captureLayout(h, panel, tight);
	ASSERT_EQ(strict.issues.size(), 1u);
	EXPECT_EQ(strict.issues.front().kind, LayoutIssueKind::TextTruncated);
	EXPECT_EQ(strict.issues.front().severity(), LayoutSeverity::Error);
}

TEST(Wg2Layout, CompressedToZeroHasNoInventedHitAndHiddenIsSilent) {
	Harness h;
	HBox<"row", RectProbe<"fixed">, Button<"action">> row;
	row.marginX = 0; row.marginY = 0; row.spacing = 0;
	setFixedWidth(row.at<"fixed">(), 90);
	auto& action = row.at<"action">();
	action.label = "OK";
	setWarnOnCompression(action);
	const auto f = captureLayout(h, row, {10, 10, 90, 40});
	ASSERT_EQ(f.issues.size(), 1u);
	EXPECT_EQ(f.issues[0].kind, LayoutIssueKind::CompressedBelowHint);
	EXPECT_GT(f.issues[0].excess.w, 0);
	const auto& record = f.records.at(f.issues[0].node);
	EXPECT_FALSE(record.hit);
	EXPECT_FALSE(record.submitted);
	setVisible(action, false);
	EXPECT_TRUE(captureLayout(h, row, {10, 10, 90, 40}).issues.empty());
}

TEST(Wg2Layout, CanvasPartsReportClipOverlapAndTextSeparately) {
	Harness h;
	PartProbe probe;
	auto capture = [&] { return captureLayout(h, probe, {20, 20, 120, 40}); };
	const auto f = capture();
	ASSERT_EQ(f.records.size(), 6u);
	EXPECT_FALSE(f.records.front().submitted);
	EXPECT_FALSE(f.records.front().reported);
	for (std::size_t i = 1; i < f.records.size(); ++i) {
		EXPECT_EQ(f.records[i].parent, 0u);
		EXPECT_EQ(f.records[i].role, LayoutRole::Part);
		EXPECT_TRUE(f.records[i].reported);
	}
	EXPECT_EQ(f.records[1].path, "/paint/title");
	EXPECT_EQ(f.records[4].path, "/paint/value");
	EXPECT_FLOAT_EQ(f.records[4].clip.w, 10);
	ASSERT_EQ(f.issues.size(), 5u);
	const auto check = [&](LayoutIssueKind kind, std::size_t node, float width, std::size_t sibling = noLayoutNode) {
		auto it = std::ranges::find(f.issues, kind, &LayoutIssue::kind);
		ASSERT_NE(it, f.issues.end());
		EXPECT_EQ(it->node, node);
		EXPECT_EQ(it->sibling, sibling);
		EXPECT_FLOAT_EQ(it->excess.w, width);
	};
	check(LayoutIssueKind::TextTruncated, 1, 10);
	check(LayoutIssueKind::Clipped, 4, 20);
	check(LayoutIssueKind::Overflow, 5, 4);
	check(LayoutIssueKind::HitConflict, 2, 10, 1);
	check(LayoutIssueKind::PartOverlap, 2, 10, 1);
	probe.overlap = false;
	EXPECT_EQ(capture().issues.size(), 3u);
	setEnabled(probe, false);
	const auto disabled = capture();
	EXPECT_FALSE(disabled.records.at(1).hit);
	setVisible(probe, false);
	EXPECT_TRUE(capture().records.empty());
	reportLayoutPart("outside", {});
}

TEST(Wg2Layout, SizeEditsPreserveOtherAxesAndValidateBeforeCommit) {
	Button<"go"> go;
	setSizeOverrides(go, {.minW = 20, .fixedWEm = 4, .fixedHEm = 3, .shrinkPriority = 7});
	setRequireFullText(go);
	setWarnOnCompression(go);
	setFixedWidth(go, 100);
	EXPECT_EQ(sizeOf(go).fixedWEm, -1);
	EXPECT_EQ(sizeOf(go).fixedHEm, 3);
	setFixedHeight(go, 40);
	EXPECT_EQ(sizeOf(go).fixedHEm, -1);
	updateSizeOverrides(go, [](auto& s) { s.maxW = 150; });
	const auto before = sizeOf(go);
	EXPECT_TRUE(before.warnOnCompression && before.requireFullText);
	EXPECT_EQ(before.shrinkPriority, 7);
	EXPECT_EQ(before.fixedW, 100);
	EXPECT_EQ(before.fixedH, 40);
	EXPECT_THROW(updateSizeOverrides(go, [](auto& s) { s.maxW = 1; }), std::invalid_argument);
	EXPECT_EQ(sizeOf(go), before);
	setSizeOverrides(go, {});
	EXPECT_EQ(sizeOf(go), SizeOverrides{});
}

TEST(Wg2Layout, LayoutCandidateMeasuresHiddenRowsWithoutChangingLiveCaches) {
	Harness h;
	Card<"card", VBox<"col", RectProbe<"wave">, RectProbe<"info">>> card;
	card.marginX = 0; card.marginY = 0;
	card.paddingX = 0; card.paddingY = 2;
	auto& col = card.child;
	col.marginX = 0; col.marginY = 0; col.spacing = 5;
	auto& wave = col.at<"wave">();
	auto& info = col.at<"info">();
	info.h = 40;
	setFixedHeight(wave, 20);
	setVisible(info, false);
	LayoutCandidate full;
	full.setVisible(info, true);
	full.setSizeOverrides(wave, {.fixedH = 60});
	full.setLength(col.spacing, 10);
	full.setLength(col.marginY, 2);
	full.setLength(card.paddingY, 4);
	h.inFrame([&] {
		detail::LayoutScope scope;
		detail::LayoutTrace trace;
		detail::TraceScope tracing(&trace);
		const auto split = responsiveSplit({0,0,400,80}, wave, card);
		EXPECT_FLOAT_EQ(split.secondHint.h, 24);
		const auto version = widgetChrome(card).version;
		EXPECT_FLOAT_EQ(full.measureAtWidth(card, split.second.w).h, 122);
		EXPECT_EQ(widgetChrome(card).version, version);
		EXPECT_FLOAT_EQ(hintOf(card, {split.second.w, 0}).h, 24);
		EXPECT_FALSE(trace.measured.contains(&widgetChrome(info)));
		EXPECT_EQ(wave.drawCount + info.drawCount, 0);
		EXPECT_FALSE(widgetChrome(info).shown());
		EXPECT_EQ(col.spacing.get(), 5);
		full.apply();
		EXPECT_FLOAT_EQ(measureAtWidth(card, split.second.w).h, 122);
		EXPECT_TRUE(widgetChrome(info).shown());
		EXPECT_EQ(sizeOf(wave).fixedH, 60);
		const auto current = widgetChrome(wave).version;
		full.apply();
		EXPECT_EQ(widgetChrome(wave).version, current);
	});
}

TEST(Wg2Layout, LayoutCandidateBoundarySweepKeepsFocusAndEditingIdentity) {
	Harness h;
	RectProbe<"list"> list;
	VBox<"detail", InputText<"edit">, TextWrapped<"info">> detail;
	detail.marginX = 0; detail.marginY = 0; detail.spacing = 4;
	auto& input = detail.at<"edit">();
	auto& info = detail.at<"info">();
	info.text = "This is enough text to wrap when only a small amount of horizontal space is available.";
	LayoutCandidate full, compact, discarded;
	full.setVisible(info, true);
	compact.setVisible(info, false);
	discarded.setVisible(input, false);
	float width = 300, height = 240;
	auto draw = [&] {
		const auto split = responsiveSplit({20,20,width,height}, list, detail,
			{.gap=10, .firstMinimum={150,30}, .secondMinimum={140,40}});
		EXPECT_EQ(split.horizontal, width >= 300);
		(void)discarded.measureAtWidth(detail, split.second.w);
		const auto minimum = full.measureAtWidth(detail, split.second.w).h;
		const bool fits = minimum <= split.second.h;
		(fits ? full : compact).apply();
		layout(list, split.first);
		layout(detail, split.second);
		EXPECT_EQ(widgetChrome(info).shown(), fits);
	};
	h.inFrame(draw);
	const auto r = itemStateOf(input).rect;
	h.click(r.x + 5, r.y + 4, draw);
	h.typeText("draft");
	const auto id = itemStateOf(input).id;
	float threshold{};
	h.inFrame([&] { threshold = full.measureAtWidth(detail, 145).h; draw(); });
	for (float delta : {-1.f, 0.f, 1.f, 0.f, -1.f}) {
		height = threshold + delta;
		h.inFrame(draw);
		EXPECT_EQ(widgetChrome(info).shown(), delta >= 0);
		EXPECT_TRUE(hasFocus(input));
	}
	height = 240;
	for (float w : {299.f, 300.f, 301.f, 300.f, 299.f}) {
		width = w;
		h.inFrame(draw);
		EXPECT_EQ(itemStateOf(input).id, id);
		EXPECT_TRUE(hasFocus(input));
		EXPECT_STREQ(input.c_str(), "draft");
	}
}

TEST(Wg2Layout, LayoutCandidateRestoresScopeAfterException) {
	struct Throwing {
		ChromeSlot chromeSlot{};
		Size hint(const Size&) const { throw std::runtime_error("measurement failed"); }
		void draw(const Rect&) {}
	} bad;
	Harness h;
	LayoutCandidate candidate;
	LayoutCandidate nested;
	candidate.setVisible(bad, true);
	h.inFrame([&] {
		detail::LayoutTrace trace;
		detail::TraceScope tracing(&trace);
		EXPECT_THROW(candidate.measureAtWidth(bad, 120), std::runtime_error);
		EXPECT_EQ(detail::measuring, nullptr);
		EXPECT_EQ(detail::trace, &trace);
		EXPECT_THROW(nested.measureAtWidth(bad, -1), std::invalid_argument);
		setVisibleFn(bad, [] { return true; });
		EXPECT_THROW(nested.setVisible(bad, false), std::invalid_argument);
	});
}

TEST(Wg2Layout, CanvasPartReplayKeepsUnknownGeometryAndRespectsAncestorClip) {
	struct Paint {
		ChromeSlot chromeSlot{};
		std::uint64_t version = 1;
		std::uint64_t cacheSignature() const { return version; }
		Size hint(const Size&) const { return {100, 30}; }
		void draw(const Rect& r) {
			auto p = backend::GetCursorScreenPos();
			Rect body{p.x, p.y, r.w, r.h};
			Canvas::window().rectFilled(body, color(ColorSlot::CheckMark));
			reportLayoutPart("stripe", body, {.requireUnclipped = true});
		}
	};
	Harness h;
	HBox<"parent", Paint> row;
	row.marginX = 0; row.marginY = 0;
	auto& paint = row.child<0>();
	setFixedWidth(paint, 100);
	for (int pass = 0; pass < 3; ++pass) {
		if (pass == 2) ++paint.version;
		const auto f = captureLayout(h, row, {10, 20, 80, 30});
		ASSERT_EQ(f.records.size(), pass == 1 ? 2u : 3u);
		EXPECT_EQ(f.records[1].replayed, pass == 1);
		EXPECT_FALSE(f.records[1].submitted);
		auto clipped = std::ranges::find(f.issues, LayoutIssueKind::Clipped, &LayoutIssue::kind);
		if (pass == 1) EXPECT_EQ(clipped, f.issues.end());
		else {
			ASSERT_NE(clipped, f.issues.end());
			EXPECT_FLOAT_EQ(clipped->excess.w, 20);
			EXPECT_EQ(clipped->node, 2u);
		}
	}
}

TEST(Wg2Layout, LayoutCandidatePreservesSelectionAndScrollAcrossSplitBoundary) {
	Harness h;
	VirtualList<"list"> list;
	list.rowCount = 200;
	list.rowHeight = 18;
	std::vector<int> shown;
	int selected = 85;
	list.selected = &selected;
	list.text = [&](int i) { shown.push_back(i); return std::to_string(i); };
	list.scrollTo = selected;
	VBox<"detail", Label<"name">, Label<"time">> panel;
	panel.at<"name">().text = "Selected";
	panel.at<"time">().text = "Duration";
	LayoutCandidate full, compact;
	full.setVisible(panel.at<"time">(), true);
	compact.setVisible(panel.at<"time">(), false);
	auto draw = [&](float width) {
		shown.clear();
		h.inFrame([&] {
			const auto split = responsiveSplit({20,20,width,240}, list, panel, {
				.gap = 10, .firstStackedFraction = .7f, .firstMinimum = {160,80}, .secondMinimum = {130,40}});
			EXPECT_EQ(split.horizontal, width >= 300);
			(void)full.measureAtWidth(panel, split.second.w);
			(void)compact.measureAtWidth(panel, split.second.w);
			(split.horizontal ? full : compact).apply();
			layout(list, split.first);
			layout(panel, split.second);
		});
	};
	draw(301);
	for (float width : {301.f, 300.f, 299.f, 300.f, 301.f, 299.f}) {
		draw(width);
		EXPECT_EQ(selected, 85);
		EXPECT_EQ(list.scrollTo.get(), -1);
		ASSERT_FALSE(shown.empty());
		EXPECT_GT(shown.front(), 0);
		EXPECT_TRUE(std::ranges::contains(shown, selected));
	}
}

TEST(Wg2Layout, LayoutCandidateValidatesBeforeChangingAnyLiveProperty) {
	VBox<"panel", Button<"a">, Button<"b">> panel;
	auto& a = panel.at<"a">();
	auto& b = panel.at<"b">();
	LayoutCandidate plan;
	plan.setLength(panel.spacing, 24);
	plan.setVisible(a, false);
	plan.setSizeOverrides(b, {.minH = 18});
	EXPECT_THROW(plan.setSizeOverrides(b, {.minH=40, .maxH=18}), std::invalid_argument);
	EXPECT_THROW(plan.setLength(panel.spacing, std::numeric_limits<float>::infinity()), std::invalid_argument);
	setVisibleFn(a, [] { return true; });
	EXPECT_THROW(plan.apply(), std::logic_error);
	EXPECT_EQ(panel.spacing.get(), -1);
	EXPECT_EQ(sizeOf(b), SizeOverrides{});
	EXPECT_TRUE(widgetChrome(a).shown());
}

TEST(Wg2Layout, RootCompressionIsOptInAndDoesNotChangeButtonGeometry) {
	Harness h;
	Button<"action"> action{"Long caption"};
	const Rect bounds{10,20,45,12};
	const auto quiet = captureLayout(h, action, bounds);
	EXPECT_TRUE(quiet.issues.empty());
	setWarnOnCompression(action);
	const auto tracked = captureLayout(h, action, bounds);
	ASSERT_EQ(tracked.issues.size(), 1u);
	EXPECT_EQ(tracked.issues.front().kind, LayoutIssueKind::CompressedBelowHint);
	ASSERT_TRUE(tracked.records[0].hit);
	ASSERT_TRUE(quiet.records[0].hit);
	EXPECT_FLOAT_EQ(tracked.records[0].hit->w, quiet.records[0].hit->w);
	EXPECT_FLOAT_EQ(tracked.records[0].hit->h, quiet.records[0].hit->h);
	setWarnOnCompression(action, false);
	EXPECT_TRUE(captureLayout(h, action, bounds).issues.empty());
}
