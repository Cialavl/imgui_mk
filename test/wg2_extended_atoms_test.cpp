module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;
using wg2test::Harness;

TEST(Wg2Component, ExtendedButtonsAndLinksRespondToClicks) {
	Harness h;
	int invisibleClicks = 0, arrowClicks = 0, linkClicks = 0;
	InvisibleButton<Id("invisible")> invisible;
	invisible.size = Vec2(80.0f, 24.0f);
	invisible.onClick = [&] { ++invisibleClicks; };
	ArrowButton<Id("arrow")> arrow;
	arrow.direction = Dir::Down;
	arrow.onClick = [&] { ++arrowClicks; };
	TextLink<Id("link")> link;
	link.label = "Open details";
	link.onClick = [&] { ++linkClicks; };
	auto body = [&] {
		layout(invisible, Rect{20.0f, 20.0f, 80.0f, 24.0f});
		layout(arrow, Rect{20.0f, 60.0f, 24.0f, 24.0f});
		layout(link, Rect{20.0f, 100.0f, 120.0f, 24.0f});
	};

	h.click(30.0f, 30.0f, body);
	h.click(30.0f, 70.0f, body);
	h.click(30.0f, 110.0f, body);
	EXPECT_EQ(invisibleClicks, 1);
	EXPECT_EQ(arrowClicks, 1);
	EXPECT_EQ(linkClicks, 1);
}

TEST(Wg2Component, ExtendedDisplayHelpersDrawWithNativeOptions) {
	Harness h;
	std::vector<float> samples{0.1f, 0.5f, 0.3f, 0.8f};
	h.inFrame([&] {
		TextLinkOpenURL<Id("url")> url;
		url.label = "Documentation";
		url.url = "https://example.invalid";
		layout(url, Rect{20.0f, 20.0f, 160.0f, 24.0f});

		TextDisabled<Id("disabled")> disabled;
		disabled.text = "Disabled text";
		layout(disabled, Rect{20.0f, 50.0f, 160.0f, 24.0f});
		Bullet<Id("dot")> bullet;
		EXPECT_GT(bullet.hint(Size{}).w, 0.0f);
		layout(bullet, Rect{20.0f, 80.0f, 20.0f, 20.0f});

		PlotLines<Id("lines-full")> lines;
		lines.name = "Lines";
		lines.values = &samples;
		lines.overlayText = "overlay";
		lines.scaleMin = 0.0f;
		lines.scaleMax = 1.0f;
		layout(lines, Rect{20.0f, 110.0f, 240.0f, 60.0f});
		PlotHistogram<Id("histogram")> histogram;
		histogram.name = "Histogram";
		histogram.values = &samples;
		histogram.overlayText = "histogram";
		layout(histogram, Rect{20.0f, 180.0f, 240.0f, 60.0f});

		Value<Id("value-bool"), bool> vb; vb.prefix = "bool"; vb.value = true; layout(vb, Rect{20.0f, 250.0f, 120.0f, 20.0f});
		Value<Id("value-int"), std::int32_t> vi; vi.prefix = "int"; vi.value = 7; layout(vi, Rect{20.0f, 275.0f, 120.0f, 20.0f});
		Value<Id("value-uint"), std::uint32_t> vu; vu.prefix = "uint"; vu.value = 8; layout(vu, Rect{20.0f, 300.0f, 120.0f, 20.0f});
		Value<Id("value-float"), float> vf; vf.prefix = "float"; vf.value = 0.5f; vf.floatFormat = "%.2f"; layout(vf, Rect{20.0f, 325.0f, 120.0f, 20.0f});

		ImageButton<Id("image-full")> image;
		image.size = Vec2(32.0f, 32.0f);
		image.uv0 = Vec2(0.25f, 0.25f);
		image.uv1 = Vec2(0.75f, 0.75f);
		image.background = Vec4(0.1f, 0.1f, 0.1f, 1.0f);
		image.tint = Vec4(1.0f, 0.9f, 0.8f, 1.0f);
		layout(image, Rect{20.0f, 360.0f, 32.0f, 32.0f});
	});
}

TEST(Wg2Component, ColorButtonAndExtendedColorOptionsDraw) {
	Harness h;
	int clicks = 0;
	ColorButton<Id("color-button")> button;
	button.color = Vec4(0.2f, 0.4f, 0.8f, 0.5f);
	button.flags = coloreditflags::AlphaPreviewHalf;
	button.size = Vec2(48.0f, 24.0f);
	button.onClick = [&] { ++clicks; };
	auto body = [&] { layout(button, Rect{20.0f, 20.0f, 48.0f, 24.0f}); };
	h.click(30.0f, 30.0f, body);
	EXPECT_EQ(clicks, 1);

	std::array<float, 3> rgb{0.1f, 0.2f, 0.3f};
	std::array<float, 4> rgba{0.1f, 0.2f, 0.3f, 0.4f};
	h.inFrame([&] {
		setColorEditOptions(coloreditflags::DisplayRGB);
		ColorEdit3<Id("color-edit-full")> edit;
		edit.color = &rgb;
		edit.flags = coloreditflags::DisplayRGB;
		layout(edit, Rect{20.0f, 60.0f, 260.0f, 24.0f});
		ColorPicker4<Id("color-picker-full")> picker;
		picker.color = &rgba;
		picker.refColor = &rgba;
		picker.flags = coloreditflags::DisplayRGB;
		layout(picker, Rect{20.0f, 100.0f, 260.0f, 320.0f});
	});
}

TEST(Wg2Component, NaturalButtonAndSeparatorMatchNativeMetrics) {
	Harness h;
	Button<"button"> button{"Go"};
	Separator<"sep"> separator;
	h.inFrame([&] {
		layout(button, {10, 10, 180, 24});
		EXPECT_FLOAT_EQ(button.hint({}).w, itemStateOf(button).rect.w);
		EXPECT_FLOAT_EQ(separator.hint({}).h, backend::Style().itemSpacing.y);
	});
}

TEST(Wg2Component, FixedInvisibleButtonAndImageHaveIndependentItemBounds) {
	Harness h;
	InvisibleButton<"zone"> zone;
	int clicks{};
	zone.onClick = [&] { ++clicks; };
	setFixedSize(zone, 120, 36);
	Image<"preview"> preview;
	setFixedSize(preview, 92, 27);
	auto body = [&] {
		layout(zone, {20, 20, 120, 36});
		layout(preview, {20, 72, 92, 27});
	};
	h.click(123, 48, body);
	EXPECT_EQ(clicks, 1);
	EXPECT_FLOAT_EQ(itemStateOf(zone).rect.w, 120);
	EXPECT_FLOAT_EQ(itemStateOf(zone).rect.h, 36);
	EXPECT_FLOAT_EQ(itemStateOf(preview).rect.w, 92);
	EXPECT_FLOAT_EQ(itemStateOf(preview).rect.h, 27);
	EXPECT_NE(itemStateOf(zone).rect.y, itemStateOf(preview).rect.y);
}

TEST(Wg2Component, EllipsisUsesLongestCompletePrefixThatFits) {
	Harness h;
	h.inFrame([&] {
		const std::string text = "中中文本截断测试示例";
		const float dots = detail::cachedTextSize("...").x;
		const float one = detail::cachedTextSize("中").x;
		EXPECT_EQ(detail::ellipsize(text, dots + one), "中...");
		const char raw[] = {'A'};
		EXPECT_EQ(detail::ellipsize(std::string_view(raw, 1), 1), "...");
	});
}

TEST(Wg2Component, NumericFormatsMatchOneArgumentAndKeepLiteralPercents) {
	using backend::NumericFormat;
	using enum ScalarDataType;
	EXPECT_STREQ(NumericFormat(Float, "gain %.2f%%"), "gain %.2f%%");
	EXPECT_STREQ(NumericFormat(S32, "%04d"), "%04d");
	EXPECT_STREQ(NumericFormat(U64, "%016llx"), "%016llx");
	EXPECT_STREQ(NumericFormat(Double, ""), "");
	EXPECT_EQ(NumericFormat(S32, "%lld"), nullptr);
	EXPECT_EQ(NumericFormat(U64, "%d"), nullptr);
	for (const auto* bad : {"%s", "%n", "%f %f", "%*f", "%.*f", "%d", "%", "%99999999999f"})
		EXPECT_EQ(NumericFormat(Float, bad), nullptr);
	Harness h;
	h.inFrame([&] {
		Value<"ratio", float> value;
		value.floatFormat = "%s";
		layout(value, {20, 20, 100, 40});
		backend::TextUnformattedRange("safe", 0, std::string_view::npos);
		backend::TextUnformattedRange("safe", 5, 1);
		backend::TextUnformattedRange({}, 0, 0);
	});
}

TEST(Wg2Component, WidgetCallbacksRestoreIdAndDisabledScopeOnExit) {
	Harness h;
	wg2test::FnProbe<"guard"> probe;
	Button<"next"> button{"next"};
	int clicks{};
	button.onClick = [&] { ++clicks; };
	auto body = [&] {
		const auto before = backend::GetID("survivor");
		setEnabled(probe, false);
		probe.fn = [&] { setEnabled(probe, true); };
		layout(probe, {1, 1, 32, 12});
		setEnabled(probe, false);
		probe.fn = [] { throw std::runtime_error("expected"); };
		EXPECT_THROW(drawFlow(probe), std::runtime_error);
		EXPECT_EQ(backend::GetID("survivor"), before);
		layout(button, {20, 20, 70, 32});
	};
	h.click(28, 27, body);
	EXPECT_EQ(clicks, 1);
}

TEST(Wg2Component, ClippedAnimationsDoNotKeepWindowAwake) {
	Harness h;
	Spinner<"spin"> spin;
	ToastHost notices;
	notices.toast("saved");
	h.inFrame([&] {
		consumeFrameRequests();
		layout(spin, {20, 9000, 24, 24});
		layout(notices, {60, 9000, 140, 60});
		EXPECT_EQ(consumeFrameRequests(), 0);
		layout(spin, {20, 20, 24, 24});
		EXPECT_GT(consumeFrameRequests(), 0);
		layout(notices, {60, 20, 140, 60});
		EXPECT_GT(consumeFrameRequests(), 0);
	});
}
