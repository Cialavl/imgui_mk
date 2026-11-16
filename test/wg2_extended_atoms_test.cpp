#include <gtest/gtest.h>
#include "wg2_test_harness.h"
#include <array>
#include <string>
#include <vector>

using namespace Mk::wg2;
using wg2test::Harness;

TEST(Wg2Component, ExtendedButtonsAndLinksRespondToClicks) {
	Harness h;
	int invisibleClicks = 0, arrowClicks = 0, linkClicks = 0;
	InvisibleButton<Id("invisible")> invisible;
	invisible.size = ImVec2(80.0f, 24.0f);
	invisible.onClick = [&] { ++invisibleClicks; };
	ArrowButton<Id("arrow")> arrow;
	arrow.direction = ImGuiDir_Down;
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
		image.size = ImVec2(32.0f, 32.0f);
		image.uv0 = ImVec2(0.25f, 0.25f);
		image.uv1 = ImVec2(0.75f, 0.75f);
		image.background = ImVec4(0.1f, 0.1f, 0.1f, 1.0f);
		image.tint = ImVec4(1.0f, 0.9f, 0.8f, 1.0f);
		layout(image, Rect{20.0f, 360.0f, 32.0f, 32.0f});
	});
}

TEST(Wg2Component, ColorButtonAndExtendedColorOptionsDraw) {
	Harness h;
	int clicks = 0;
	ColorButton<Id("color-button")> button;
	button.color = ImVec4(0.2f, 0.4f, 0.8f, 0.5f);
	button.flags = ImGuiColorEditFlags_AlphaPreviewHalf;
	button.size = ImVec2(48.0f, 24.0f);
	button.onClick = [&] { ++clicks; };
	auto body = [&] { layout(button, Rect{20.0f, 20.0f, 48.0f, 24.0f}); };
	h.click(30.0f, 30.0f, body);
	EXPECT_EQ(clicks, 1);

	std::array<float, 3> rgb{0.1f, 0.2f, 0.3f};
	std::array<float, 4> rgba{0.1f, 0.2f, 0.3f, 0.4f};
	h.inFrame([&] {
		setColorEditOptions(ImGuiColorEditFlags_DisplayRGB);
		ColorEdit3<Id("color-edit-full")> edit;
		edit.color = &rgb;
		edit.flags = ImGuiColorEditFlags_DisplayRGB;
		layout(edit, Rect{20.0f, 60.0f, 260.0f, 24.0f});
		ColorPicker4<Id("color-picker-full")> picker;
		picker.color = &rgba;
		picker.refColor = &rgba;
		picker.flags = ImGuiColorEditFlags_DisplayRGB;
		layout(picker, Rect{20.0f, 100.0f, 260.0f, 320.0f});
	});
}
