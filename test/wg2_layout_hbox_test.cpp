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
