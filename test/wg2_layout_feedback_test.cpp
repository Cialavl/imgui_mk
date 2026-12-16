module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

namespace {
LayoutFrame frameOf(Harness& h, auto&& draw) {
	detail::LayoutTrace trace;
	h.inFrame([&] {
		detail::TraceScope scope(&trace);
		draw();
		trace.finish(false);
	});
	return std::move(trace.frame);
}
}

TEST(Wg2Layout, R12ChildEdgesMatchFractionalAllocationAndCatchRealOverflow) {
	Harness h(24);
	Card<"card", ChildRegion<"view">> card;
	card.marginX = 0; card.marginY = 0;
	card.child.padding = Vec2{0, 0};
	Rect edge;
	float extra{};
	card.child.body = [&](const Vec2&) {
		edge = metrics::screenContentRect();
		Canvas::window().rectFilled(edge, color(ColorSlot::CheckMark));
		reportLayoutPart("edge", edge, {.hit = edge, .requireUnclipped = true});
		if (!extra) return;
		const auto [x,y,w,height] = edge;
		reportLayoutPart("left", {x-extra,y,w,height});
		reportLayoutPart("top", {x,y-extra,w,height});
		reportLayoutPart("right", {x,y,w+extra,height});
		// 只越过命中区的下边缘，刻意与 edge 共用同一主体。
		reportLayoutPart("bottom", edge, {.hit = Rect{x,y,w,height+extra}, .allowOverlap = true});
	};
	for (float fraction : {0.f, .25f, .5f, .75f, .99f}) {
		card.paddingX = 3 + fraction;
		card.paddingY = 5 + fraction;
		for (float delta : {0.f, 1.f, 0.f, -1.f, 0.f}) {
			const Rect area{20,30,180.5f+delta,100.75f-delta};
			const auto draw = [&] { layout(card, area); };
			extra = 0;
			h.inFrame(draw);
			const auto untraced = edge;
			const auto f = frameOf(h, draw);
			ASSERT_EQ(f.records.size(), 3u);
			const auto& view = f.records[1];
			EXPECT_FLOAT_EQ(view.fontSize, 24);
			ASSERT_TRUE(view.childBounds);
			EXPECT_FLOAT_EQ(view.allocated.x, 23 + fraction);
			EXPECT_FLOAT_EQ(view.allocated.y, 35 + fraction);
			EXPECT_FLOAT_EQ(edge.x, view.allocated.x);
			EXPECT_FLOAT_EQ(edge.y, view.allocated.y);
			EXPECT_FLOAT_EQ(edge.x + edge.w, std::trunc(view.allocated.x) + std::trunc(view.allocated.w));
			EXPECT_FLOAT_EQ(edge.y + edge.h, std::trunc(view.allocated.y) + std::trunc(view.allocated.h));
			EXPECT_FLOAT_EQ(edge.x, untraced.x);
			EXPECT_FLOAT_EQ(edge.w, untraced.w);
			EXPECT_FLOAT_EQ(edge.h, f.records.back().clip.h);
			EXPECT_FLOAT_EQ(edge.w, f.records.back().clip.w);
			EXPECT_TRUE(f.issues.empty());
			for (float overflow : {1.f, 2.f}) {
				extra = overflow;
				const auto failed = frameOf(h, draw);
				ASSERT_EQ(failed.issues.size(), 4u);
				for (const auto& issue : failed.issues) {
					EXPECT_EQ(issue.kind, LayoutIssueKind::Overflow);
					EXPECT_NEAR(std::max(issue.excess.w, issue.excess.h), overflow, .001f);
				}
			}
		}
	}
}

TEST(Wg2Layout, R12ChildPreservesAncestorClipAndRestoresOuterScope) {
	Harness h;
	ChildRegion<"outer"> outer;
	ChildRegion<"inner"> inner;
	outer.padding = Vec2{0,0};
	inner.padding = Vec2{0,0};
	inner.body = [](const Vec2&) {
		reportLayoutPart("inside", metrics::screenContentRect(), {.requireUnclipped = true});
	};
	outer.body = [&](const Vec2& pos) {
		const Rect before = metrics::screenContentRect();
		layout(inner, {10.75f,10.75f,40,30});
		backend::SetCursorPos(pos);
		const Rect after = metrics::screenContentRect();
		EXPECT_FLOAT_EQ(before.w, after.w);
		EXPECT_FLOAT_EQ(before.x, after.x);
		reportLayoutPart("edge", after, {.requireUnclipped = true});
	};
	const auto frame = frameOf(h, [&] {
		backend::PushClipRect({0,0},{100,200}, true);
		layout(outer, {20.75f,20.75f,100,80});
		backend::PopClipRect();
	});
	ASSERT_EQ(frame.issues.size(), 1u);
	EXPECT_EQ(frame.issues.front().kind, LayoutIssueKind::Clipped);
	EXPECT_FLOAT_EQ(frame.issues.front().excess.w, 20);
}

TEST(Wg2Layout, R12BorderAndScrollKeepContentSeparateFromClipping) {
	Harness h;
	ChildRegion<"view"> view;
	view.border = true;
	view.padding = Vec2{0,0};
	Rect edge;
	float scroll{};
	view.body = [&](const Vec2&) {
		edge = metrics::screenContentRect();
		scroll = backend::GetScrollY();
		reportLayoutPart("edge", edge, {.requireUnclipped = true});
		backend::Dummy({20,300});
		backend::SetScrollY(30);
	};
	auto draw = [&] { layout(view, {20.75f,30.75f,140,70}); };
	const auto first = frameOf(h, draw);
	EXPECT_TRUE(first.issues.empty());
	const auto y = edge.y;
	EXPECT_GT(y, 30.75f);
	h.inFrame(draw);
	const auto scrolled = frameOf(h, draw);
	EXPECT_FLOAT_EQ(scroll, 30);
	EXPECT_FLOAT_EQ(edge.y, y - scroll);
	ASSERT_EQ(scrolled.issues.size(), 1u);
	EXPECT_EQ(scrolled.issues[0].kind, LayoutIssueKind::Clipped);
	EXPECT_NEAR(scrolled.issues[0].excess.h, scroll, .01f);
}

TEST(Wg2Layout, R13ContentWidthCallbackRestoresWindowOnException) {
	Harness h;
	ScrollArea<"scroll", Label<"caption">> scroll;
	scroll.onContentWidth = [](float) { throw std::runtime_error("cancel"); };
	h.inFrame([&] {
		auto host = backend::WindowDrawList();
		EXPECT_THROW(layout(scroll, Rect(20,20,140,80)), std::runtime_error);
		EXPECT_EQ(backend::WindowDrawList(), host);
	});
}

TEST(Wg2Layout, R13PreviewWidthsUseLocalStyleAndTrackSelection) {
	for (float pixels : {16.f, 24.f}) {
		Harness h(pixels);
		Combo<"device"> device;
		SearchCombo<"search"> search;
		const char* options[]{"CPU", "CPU（基础包训练）", ""};
		int selected = 0;
		device.name = "##device";
		device.items = options;
		device.current = &selected;
		device.count = 3;
		search.name = "设备##search";
		search.items = {options[0], options[1], options[2]};
		search.placeholder = "选择";
		search.selected = &selected;
		const WidgetStyle local{.borderSize = 2.f, .padding = Vec2{7, 3}};
		setStyle(device, local);
		setStyle(search, local);
		setRequireFullText(device);
		setRequireFullText(search);
		float full{}, label{};
		h.inFrame([&] {
			const auto before = backend::Style().framePadding;
			full = std::ceil(metrics::textSize(options[1]).x + pixels + 6 + 14);
			label = metrics::textSize("设备").x + backend::Style().itemInnerSpacing.x;
			EXPECT_FLOAT_EQ(device.requiredWidth(ComboWidth::Longest), full);
			EXPECT_FLOAT_EQ(device.requiredWidth(options[1]), full);
			EXPECT_FLOAT_EQ(search.requiredWidth(ComboWidth::Longest), full + label);
			EXPECT_LT(device.requiredWidth(), full);
			EXPECT_FLOAT_EQ(hintOf(device, {}).w, 220);
			EXPECT_FLOAT_EQ(hintOf(search, {123,0}).w, 123);
			selected = 2;
			EXPECT_FLOAT_EQ(device.requiredWidth(), pixels + 20);
			selected = -1;
			EXPECT_FLOAT_EQ(search.requiredWidth(), search.requiredWidth("选择"));
			search.placeholder = "Long placeholder is not a selectable option";
			EXPECT_FLOAT_EQ(search.requiredWidth(ComboWidth::Longest), full + label);
			EXPECT_EQ(backend::Style().framePadding, before);
		});
		selected = 1;
		for (float delta : {-1.f, 0.f, 1.f, 0.f, -1.f}) {
			auto frame = frameOf(h, [&] {
				layout(device, {10,20,full+delta,40});
				layout(search, {10,70,full+label+delta,40});
			});
			ASSERT_EQ(frame.records.size(), 2u);
			for (const auto& record : frame.records) EXPECT_EQ(record.previewFits, delta >= 0);
			EXPECT_EQ(frame.issues.size(), delta < 0 ? 2u : 0u);
			for (const auto& issue : frame.issues) EXPECT_EQ(issue.kind, LayoutIssueKind::TextTruncated);
			EXPECT_EQ(selected, 1);
		}
	}
}

TEST(Wg2Layout, R13ScrollWidthSelectsLabelsBeforeRowLayoutAndPreservesFocus) {
	Harness h;
	using Row = HBox<"row", Combo<"device">, Combo<"amp">, CheckBox<"dpo">>;
	ScrollArea<"scroll", Row, InputText<"draft">, Label<"tail">> scroll;
	scroll.padding = Vec2{8, 5};
	auto& row = scroll.at<"row">();
	row.marginX = 0; row.marginY = 0; row.spacing = 4;
	auto& device = row.at<"device">();
	auto& amp = row.at<"amp">();
	auto& dpo = row.at<"dpo">();
	auto& input = scroll.at<"draft">();
	device.name = "##device"; amp.name = "##amp";
	const char* devices[]{"CPU（基础包训练）", "CUDA"};
	const char* modes[]{"FP32", "FP16（混合精度）"};
	const char* shortDevices[]{"CPU", "CUDA"};
	const char* shortModes[]{"FP32", "FP16"};
	int index = 0, precision = 1;
	bool checked{};
	device.current = &index; device.count = 2;
	amp.current = &precision; amp.count = 2;
	dpo.name = "DPO 训练"; dpo.checked = &checked;
	setRequireFullText(device); setRequireFullText(amp); setRequireFullText(dpo);
	float threshold{}, net{}, toggleWidth{};
	bool abbreviated{};
	scroll.onContentWidth = [&](float width) {
		net = width;
		const float each = std::max(device.requiredWidth(devices[0]), amp.requiredWidth(modes[1]));
		const float available = (net - toggleWidth - 2 * row.spacing.get()) / 2;
		abbreviated = available < each;
		device.items = abbreviated ? shortDevices : devices;
		amp.items = abbreviated ? shortModes : modes;
		setFixedWidth(device, available);
		setFixedWidth(amp, available);
	};
	h.inFrame([&] {
		toggleWidth = std::ceil(hintOf(dpo, {}).w);
		setFixedWidth(dpo, toggleWidth);
		threshold = 2 * std::max(device.requiredWidth(devices[0]), amp.requiredWidth(modes[1]))
			+ toggleWidth + 2 * row.spacing.get();
		(void)measureAtWidth(scroll, threshold);
		EXPECT_EQ(net, 0);
	});
	Rect area{20,20,threshold+16,140};
	auto draw = [&] { layout(scroll, area); };
	h.inFrame(draw);
	const auto edit = itemStateOf(input).rect;
	h.click(edit.x + 5, edit.y + 5, draw);
	h.typeText("draft");
	const auto id = itemStateOf(input).id;
	for (float delta : {-1.f,0.f,1.f,0.f,-1.f}) {
		area.w = threshold + 16 + delta;
		const auto frame = frameOf(h, draw);
		EXPECT_FLOAT_EQ(net, threshold + delta);
		EXPECT_EQ(abbreviated, delta < 0);
		EXPECT_EQ(index, 0);
		EXPECT_EQ(precision, 1);
		EXPECT_EQ(itemStateOf(input).id, id);
		EXPECT_TRUE(hasFocus(input));
		EXPECT_STREQ(input.c_str(), "draft");
		EXPECT_EQ(std::ranges::count(frame.records, true, &LayoutRecord::previewFits), 2);
		const auto toggle = std::ranges::find(frame.records, "/scroll/row/dpo", &LayoutRecord::path);
		ASSERT_NE(toggle, frame.records.end());
		ASSERT_TRUE(toggle->hit);
		ASSERT_TRUE(toggle->submitted);
		EXPECT_NEAR(toggle->hit->w, toggle->submitted->w, .01f);
		EXPECT_TRUE(frame.issues.empty());
	}
	area.w = threshold + 16;
	scroll.at<"tail">().text = "1\n2\n3\n4\n5\n6\n7\n8";
	h.inFrame(draw);
	h.inFrame(draw);
	EXPECT_LT(net, threshold);
	EXPECT_TRUE(abbreviated);
	EXPECT_TRUE(hasFocus(input));
	scroll.at<"tail">().text = "";
	h.inFrame(draw);
	h.inFrame(draw);
	EXPECT_FLOAT_EQ(net, threshold);
	EXPECT_FALSE(abbreviated);
	const auto box = itemStateOf(dpo).rect;
	h.click(box.x + box.w - 2, box.y + box.h / 2, draw);
	EXPECT_TRUE(checked);
}

TEST(Wg2Layout, R14DiagnosticHitStatesIncludeAncestorsAndUnknownData) {
	Harness h;
	HBox<"row", Button<"action">> row;
	row.marginX = 0; row.marginY = 0;
	auto& button = row.at<"action">();
	button.label = "Use";
	auto draw = [&] { layout(row, {20,20,120,40}); };
	const auto normal = frameOf(h, draw);
	ASSERT_EQ(normal.records.size(), 2u);
	EXPECT_EQ(normal.records[0].hitState(), LayoutHitState::NoSubmissionData);
	EXPECT_EQ(normal.records[1].hitState(), LayoutHitState::Available);
	for (bool parent : {true, false}) {
		setEnabled(row, !parent);
		setEnabled(button, parent);
		const auto f = frameOf(h, draw);
		const auto& item = f.records.back();
		EXPECT_FALSE(item.enabled);
		EXPECT_TRUE(item.submitted);
		EXPECT_FALSE(item.hit);
		EXPECT_EQ(item.hitState(), LayoutHitState::Disabled);
	}
	setEnabled(button, true);
	const auto clipped = frameOf(h, [&] {
		backend::PushClipRect({200,200},{300,300}, true);
		draw();
		backend::PopClipRect();
	});
	EXPECT_EQ(clipped.records.back().hitState(), LayoutHitState::Clipped);
	Label<"caption"> label{"Caption"};
	const auto paint = [&] { layout(label, {20,20,160,30}); };
	EXPECT_EQ(frameOf(h, paint).records[0].hitState(), LayoutHitState::Unknown);
	const auto replay = frameOf(h, paint);
	EXPECT_EQ(replay.records[0].hitState(), LayoutHitState::Replayed);
	EXPECT_FALSE(replay.records[0].hit);
	EXPECT_EQ(layoutIssueName(LayoutIssueKind::Overflow), "Overflow");
	EXPECT_EQ(layoutIssueName(LayoutIssueKind::CompressedBelowHint), "CompressedBelowHint");
	EXPECT_EQ(layoutIssueName(static_cast<LayoutIssueKind>(100)), "Unknown");
}

TEST(Wg2Layout, R14DisabledChildCannotReportInteractiveGeometry) {
	Harness h;
	ChildRegion<"paint"> view;
	setEnabled(view, false);
	view.body = [](const Vec2&) {
		const Rect rect = metrics::screenContentRect();
		reportLayoutItem(rect, rect);
		reportLayoutPart("command", rect, {.hit = rect});
	};
	const auto frame = frameOf(h, [&] { layout(view, {20,20,120,60}); });
	ASSERT_EQ(frame.records.size(), 2u);
	for (const auto& item : frame.records) {
		EXPECT_TRUE(item.reported);
		EXPECT_TRUE(item.submitted);
		EXPECT_FALSE(item.hit);
		EXPECT_EQ(item.hitState(), LayoutHitState::Disabled);
	}
}

TEST(Wg2Layout, R15WrappedTextUsesOnlyCompleteLinesAndReusesMeasuredText) {
	Harness h;
	h.inFrame([&] {
		constexpr float px = 16, line = px * 1.45f;
		const Rect box{20,20,150,2*line};
		const auto limited = metrics::wrapText(box, "第一行\n第二行 mixed text\n第三行", px, 6);
		ASSERT_EQ(limited.lines.size(), 2u);
		EXPECT_EQ(limited.lines.front(), "第一行");
		EXPECT_TRUE(limited.lines.back().ends_with("..."));
		EXPECT_TRUE(limited.truncated);
		EXPECT_FLOAT_EQ(limited.height, box.h);
		for (const auto& text : limited.lines) {
			EXPECT_TRUE(wg2test::isValidUtf8(text));
			EXPECT_LE(metrics::textSizeAt(px, text).x, box.w);
		}
		auto canvas = Canvas::window();
		const auto ink = color(ColorSlot::CheckMark);
		const int before = wg2test::checkMarkVertices();
		canvas.textWrapped(limited, ink);
		const int painted = wg2test::checkMarkVertices() - before;
		EXPECT_GT(painted, 0);
		for (const auto& text : limited.lines) canvas.text({20,150}, text, ink, px);
		EXPECT_EQ(wg2test::checkMarkVertices() - before, 2 * painted);
		// 原入口继续只按宽度与 maxLines 排版。
		EXPECT_NEAR(canvas.textWrapped(box, "one\ntwo\nthree", ink, px, 6), 3*line, .001f);
		auto exact = metrics::wrapText(box, "one\r\ntwo", px);
		EXPECT_FALSE(exact.truncated);
		EXPECT_EQ(exact.lines, (std::vector<std::string>{"one", "two"}));
		auto less = box;
		--less.h;
		auto single = metrics::wrapText(less, "one\ntwo", px);
		ASSERT_EQ(single.lines.size(), 1u);
		EXPECT_EQ(single.lines.front(), "one...");
		EXPECT_TRUE(single.truncated);
		auto capped = metrics::wrapText(box, "one\ntwo", px, 1);
		EXPECT_EQ(single.lines, capped.lines);
		less.h = line - 1;
		const auto none = metrics::wrapText(less, "text", px);
		EXPECT_TRUE(none.lines.empty());
		EXPECT_TRUE(none.truncated);
		EXPECT_EQ(none.height, 0);
		EXPECT_FALSE(metrics::wrapText(less, "", px).truncated);
		const auto blanks = metrics::wrapText({20,20,150,3*line}, "a\n\nb", px);
		EXPECT_EQ(blanks.lines, (std::vector<std::string>{"a", "", "b"}));
		const float width = metrics::textSizeAt(px, "中A文").x;
		const auto mixed = metrics::wrapText({20,20,width,2*line}, "中A文中A文", px);
		EXPECT_EQ(mixed.lines, (std::vector<std::string>{"中A文", "中A文"}));
		EXPECT_FALSE(mixed.truncated);
		const auto tiny = metrics::wrapText({20,20,1,line}, "W", px);
		EXPECT_TRUE(tiny.lines.empty());
		EXPECT_TRUE(tiny.truncated);
	});
}

TEST(Wg2Layout, R16CandidateEditsComposeAndKeepLiveConstraintsIsolated) {
	Harness h;
	VBox<"panel", RectProbe<"wave">, InputText<"draft">, Button<"play">> panel;
	panel.marginX = 0; panel.marginY = 0; panel.spacing = 0;
	auto& wave = panel.at<"wave">();
	auto& input = panel.at<"draft">();
	auto& play = panel.at<"play">();
	play.label = "Play";
	setSizeOverrides(wave, {.minW = 75, .minH = 20, .maxH = 80, .prefH = 60,
		.fixedWEm = 5, .fixedHEm = 4, .shrinkPriority = 1, .warnOnCompression = true});
	const auto original = sizeOf(wave);
	LayoutCandidate compact;
	compact.updateSizeOverrides(wave, [](auto& s) { s.fixedHEm = -1; });
	auto minimum = compact;
	minimum.setFixedHeight(wave, 20);
	minimum.setRequireFullText(play);
	minimum.setWarnOnCompression(play);
	EXPECT_THROW(minimum.updateSizeOverrides(wave, [](auto& s) { s.maxH = 10; }), std::invalid_argument);
	EXPECT_THROW(minimum.updateSizeOverrides(wave, [](auto& s) {
		s.fixedW = 0;
		throw std::runtime_error("cancel edit");
	}), std::runtime_error);
	auto draw = [&] { layout(panel, {20,20,300,150}); };
	h.inFrame(draw);
	const auto rect = itemStateOf(input).rect;
	h.click(rect.x + 3, rect.y + 4, draw);
	h.inFrame([&] {
		const auto version = widgetChrome(wave).version;
		const auto cache = widgetChrome(wave).hintCache.epoch;
		const float threshold = minimum.measureAtWidth(panel, 300).h;
		EXPECT_NEAR(compact.measureAtWidth(panel, 300).h, threshold + 40, .001f);
		EXPECT_EQ(sizeOf(wave), original);
		EXPECT_EQ(widgetChrome(wave).version, version);
		EXPECT_EQ(widgetChrome(wave).hintCache.epoch, cache);
		EXPECT_TRUE(hasFocus(input));
		EXPECT_FALSE(sizeOf(play).requireFullText);
		compact.apply();
		layout(panel, {20,20,300,threshold+1});
		EXPECT_NEAR(wave.last.h, 21, .001f);
		EXPECT_NEAR(itemStateOf(play).rect.h, hintOf(play, {}).h, .001f);
		EXPECT_TRUE(hasFocus(input));
		minimum.apply();
		auto expected = original;
		expected.fixedHEm = -1;
		expected.fixedH = 20;
		EXPECT_EQ(sizeOf(wave), expected);
		EXPECT_TRUE(sizeOf(play).requireFullText);
		EXPECT_TRUE(sizeOf(play).warnOnCompression);
		minimum.setFixedWidth(wave, 100);
		minimum.apply();
		EXPECT_EQ(sizeOf(wave).fixedW, 100);
		EXPECT_EQ(sizeOf(wave).fixedWEm, -1);
		EXPECT_EQ(sizeOf(wave).fixedH, 20);
	});
}
