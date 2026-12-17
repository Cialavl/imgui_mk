module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第一层 · 输入类控件：勾选 / 文本 / 数值 / 滑块 / 拖拽 / 下拉 / 单选 / 列表

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;
using wg2test::kItems;

TEST(Wg2Component, RadioButtonsReflectSelectionAndWriteBack) {
	Harness h;
	RadioButton<"radio"> button;
	bool selected{};
	button.name = "single";
	button.active = &selected;
	RadioGroup<"group"> group;
	const char* items[]{"same", "same", "third"};
	int current = 0;
	group.items = items;
	group.count = 3;
	group.current = &current;
	int single{}, grouped{};
	auto body = [&] {
		int before = wg2test::checkMarkVertices();
		layout(button, {20, 20, 200, 24});
		single = wg2test::checkMarkVertices() - before;
		layout(group, {20, 60, 200, 100});
		grouped = wg2test::checkMarkVertices() - single - before;
	};
	h.inFrame(body);
	EXPECT_EQ(single, 0);
	EXPECT_GT(grouped, 0);
	h.click(30, 30, body);
	EXPECT_TRUE(selected);
	h.inFrame(body);
	EXPECT_GT(single, 0);
	EXPECT_EQ(grouped, single);
	h.click(30, 96, body);
	EXPECT_EQ(current, 1);
	h.inFrame(body);
	EXPECT_EQ(grouped, single);
}

TEST(Wg2Component, ComboOnlyNotifiesOnCommittedChanges) {
	Harness h;
	Combo<"quality"> combo;
	const char* const values[] = {"small", "medium", "large"};
	combo.name = "##quality";
	combo.items = values;
	combo.count = 3;
	std::vector<int> calls;
	combo.onChange = [&](int i) {
		EXPECT_EQ(combo.selection(), i);
		calls.push_back(i);
	};
	float top{}, stride{};
	auto body = [&] {
		layout(combo, {20, 20, 220, 24});
		top = 20.f + backend::GetFrameHeight() + backend::Style().windowPadding.y;
		stride = backend::GetTextLineHeightWithSpacing();
	};
	auto pick = [&](int row) {
		h.click(45, 30, body);
		h.click(45, top + (row + .5f) * stride, body);
	};
	combo.index = 1;
	h.inFrame(body);
	EXPECT_TRUE(calls.empty());
	EXPECT_EQ(combo.preview(), "medium");
	pick(2);
	EXPECT_EQ(combo.index.get(), 2);
	pick(2);
	EXPECT_EQ(calls, std::vector<int>{2});

	int configured = 0;
	combo.current = &configured;
	configured = 2;
	h.inFrame(body);
	EXPECT_EQ(calls.size(), 1u);
	pick(0);
	EXPECT_EQ(configured, 0);
	EXPECT_EQ(calls, (std::vector<int>{2, 0}));
	combo.current = nullptr;
	EXPECT_EQ(combo.selection(), 2);
}

TEST(Wg2Component, SearchComboReadsOneSelectionSource) {
	SearchCombo<"filter"> box;
	box.items = std::vector<std::string>{"a", "b"};
	box.index = 1;
	EXPECT_EQ(box.preview(), "b");
	int other = 0;
	box.selected = &other;
	EXPECT_EQ(box.preview(), "a");
	box.selected = nullptr;
	EXPECT_EQ(box.preview(), "b");
}

TEST(Wg2Component, MultilineStringEditsTheBorrowedDocument) {
	Harness h;
	InputTextMultiline<"note", 0> editor;
	std::string note;
	editor.value = &note;
	int updates = 0;
	editor.onChange = [&](const std::string& text) {
		EXPECT_EQ(&text, &note);
		++updates;
	};
	auto body = [&] { layout(editor, {20, 20, 400, 100}); };
	h.click(30, 30, body);
	const std::string content(5000, 'a');
	h.typeText(content.c_str());
	h.inFrame(body);
	EXPECT_EQ(note, content);
	EXPECT_EQ(updates, 1);
	editor.value = nullptr;
	h.inFrame(body);
	EXPECT_EQ(updates, 1);
}

TEST(Wg2Component, EmptyFontOverridePreservesOuterFont) {
	Harness h;
	wg2test::addDefaultFont(23);
	wg2test::setupOfflineRenderer();
	h.inFrame([&] {
		const auto outer = h.font(1);
		ASSERT_TRUE(outer);
		detail::StyleScope scope(WidgetStyle{.font = outer});
		{ detail::StyleScope empty(WidgetStyle{.font = FontHandle{}}); }
		EXPECT_EQ(backend::GetFont(), outer);
	});
}

TEST(Wg2Component, InputWidgetsDrawAndBind) {
	Harness h;

	bool checked = false;
	int intVal = 3;
	float floatVal = 0.5f;
	double doubleVal = 1.5;
	std::array<int, 2> int2{1, 2};
	std::array<float, 2> float2{1.0f, 2.0f};
	int combo = 0, radioIdx = 1, listSel = 0;
	bool radioBool = false;

	h.inFrame([&] {
		InputText<Id("text"), 32> text;
		text.name = "文本";
		text.setName("hello");
		EXPECT_STREQ(text.c_str(), "hello");
		EXPECT_GT(text.hint(Size{200.0f, 0.0f}).h, 0.0f);
		layout(text, Rect{10.0f, 10.0f, 260.0f, 28.0f});

		CheckBox<Id("check")> check;
		check.name = "勾选";
		check.checked = &checked;
		EXPECT_GT(check.hint(Size{0.0f, 0.0f}).w, 0.0f);
		layout(check, Rect{10.0f, 45.0f, 200.0f, 24.0f});

		InputInt<Id("ii")> ii;      ii.name = "int";    ii.value = &intVal;
		InputFloat<Id("fi")> fi;    fi.name = "float";  fi.value = &floatVal;
		InputDouble<Id("di")> di;   di.name = "double"; di.value = &doubleVal;
		InputInt2<Id("i2")> i2;     i2.name = "int2";   i2.value = &int2;
		InputFloat2<Id("f2")> f2;   f2.name = "float2"; f2.value = &float2;
		layout(ii, Rect{10.0f, 75.0f, 260.0f, 24.0f});
		layout(fi, Rect{10.0f, 105.0f, 260.0f, 24.0f});
		layout(di, Rect{10.0f, 135.0f, 260.0f, 24.0f});
		layout(i2, Rect{10.0f, 165.0f, 260.0f, 24.0f});
		layout(f2, Rect{10.0f, 195.0f, 260.0f, 24.0f});

		SliderF<Id("sf")> sf;       sf.name = "滑块"; sf.value = &floatVal;
		SliderInt<Id("si")> si;     si.name = "整数"; si.value = &intVal;
		float angle = 0.3f;
		SliderAngle<Id("sa")> sa;   sa.name = "角度"; sa.valueRad = &angle;
		DragF<Id("df")> df;         df.name = "拖拽"; df.value = &floatVal;
		DragI<Id("di2")> di2;       di2.name = "拖拽i"; di2.value = &intVal;
		layout(sf, Rect{10.0f, 225.0f, 260.0f, 24.0f});
		layout(si, Rect{10.0f, 255.0f, 260.0f, 24.0f});
		layout(sa, Rect{10.0f, 285.0f, 260.0f, 24.0f});
		layout(df, Rect{10.0f, 315.0f, 260.0f, 24.0f});
		layout(di2, Rect{10.0f, 345.0f, 260.0f, 24.0f});

		Combo<Id("combo")> comboW;  comboW.name = "下拉"; comboW.current = &combo;
		comboW.items = kItems; comboW.count = 3;
		layout(comboW, Rect{10.0f, 375.0f, 260.0f, 24.0f});

		RadioButton<Id("rb")> rb;   rb.name = "单选"; rb.active = &radioBool;
		layout(rb, Rect{10.0f, 405.0f, 260.0f, 24.0f});

		RadioGroup<Id("rg")> rg;    rg.items = kItems; rg.count = 3; rg.current = &radioIdx;
		layout(rg, Rect{10.0f, 435.0f, 260.0f, 80.0f});

		ListBox<Id("lb")> lb;       lb.name = "列表"; lb.items = kItems; lb.count = 3; lb.current = &listSel;
		layout(lb, Rect{10.0f, 520.0f, 260.0f, 70.0f});
	});
}

static_assert(detail::scalarDataType<std::int8_t>() == ScalarDataType::S8);
static_assert(detail::scalarDataType<std::uint8_t>() == ScalarDataType::U8);
static_assert(detail::scalarDataType<std::int16_t>() == ScalarDataType::S16);
static_assert(detail::scalarDataType<std::uint16_t>() == ScalarDataType::U16);
static_assert(detail::scalarDataType<std::int32_t>() == ScalarDataType::S32);
static_assert(detail::scalarDataType<std::uint32_t>() == ScalarDataType::U32);
static_assert(detail::scalarDataType<std::int64_t>() == ScalarDataType::S64);
static_assert(detail::scalarDataType<std::uint64_t>() == ScalarDataType::U64);
static_assert(detail::scalarDataType<float>() == ScalarDataType::Float);
static_assert(detail::scalarDataType<double>() == ScalarDataType::Double);
static_assert(std::same_as<InputInt3<Id("type")>::Value, std::array<int, 3>>);
static_assert(std::same_as<InputScalar<Id("type"), double>::Value, double>);
static_assert(StaticWidget<SliderFloat4<Id("slider")>>);
static_assert(StaticWidget<DragIntRange2<Id("range")>>);
static_assert(StaticWidget<VSliderFloat<Id("vertical")>>);

TEST(Wg2Component, ScalarNumericVariantsDrawAndBind) {
	Harness h;
	std::array<int, 2> i2{1, 2};
	std::array<int, 3> i3{1, 2, 3};
	std::array<int, 4> i4{1, 2, 3, 4};
	std::array<float, 2> f2{0.1f, 0.2f};
	std::array<float, 3> f3{0.1f, 0.2f, 0.3f};
	std::array<float, 4> f4{0.1f, 0.2f, 0.3f, 0.4f};
	int intVal = 3;
	float floatVal = 0.5f;
	float rangeF0 = 1.0f, rangeF1 = 3.0f;
	int rangeI0 = 2, rangeI1 = 8;

	InputInt3<Id("ii3")> ii3; ii3.value = &i3;
	InputInt4<Id("ii4")> ii4; ii4.value = &i4;
	InputFloat3<Id("ff3")> ff3; ff3.value = &f3;
	InputFloat4<Id("ff4")> ff4; ff4.value = &f4;
	SliderFloat2<Id("sf2")> sf2; sf2.value = &f2;
	SliderFloat3<Id("sf3")> sf3; sf3.value = &f3;
	SliderFloat4<Id("sf4")> sf4; sf4.value = &f4;
	SliderInt2<Id("si2")> si2; si2.value = &i2;
	SliderInt3<Id("si3")> si3; si3.value = &i3;
	SliderInt4<Id("si4")> si4; si4.value = &i4;
	DragFloat2<Id("df2")> df2; df2.value = &f2;
	DragFloat3<Id("df3")> df3; df3.value = &f3;
	DragFloat4<Id("df4")> df4; df4.value = &f4;
	DragInt2<Id("di2v")> di2; di2.value = &i2;
	DragInt3<Id("di3v")> di3; di3.value = &i3;
	DragInt4<Id("di4v")> di4; di4.value = &i4;
	DragFloatRange2<Id("drf")> drf;
	drf.currentMin = &rangeF0; drf.currentMax = &rangeF1;
	DragIntRange2<Id("dri")> dri;
	dri.currentMin = &rangeI0; dri.currentMax = &rangeI1;
	VSliderFloat<Id("vsf")> vsf; vsf.value = &floatVal;
	VSliderInt<Id("vsi")> vsi; vsi.value = &intVal;

	h.inFrame([&] {
		const Rect row{10.0f, 10.0f, 300.0f, 24.0f};
		layout(ii3, row); layout(ii4, row);
		layout(ff3, row); layout(ff4, row);
		layout(sf2, row); layout(sf3, row); layout(sf4, row);
		layout(si2, row); layout(si3, row); layout(si4, row);
		layout(df2, row); layout(df3, row); layout(df4, row);
		layout(di2, row); layout(di3, row); layout(di4, row);
		layout(drf, row); layout(dri, row);
		layout(vsf, Rect{10.0f, 45.0f, 40.0f, 120.0f});
		layout(vsi, Rect{60.0f, 45.0f, 40.0f, 120.0f});

		auto drawScalar = [&]<class T>(T& scalar) {
			InputScalar<Id("generic"), T> w;
			w.value = &scalar;
			w.flags = inputtextflags::CharsDecimal;
			layout(w, row);
			EXPECT_EQ(w.step >= T{}, true);
		};
		std::int8_t s8 = 1; std::uint8_t u8 = 2;
		std::int16_t s16 = 3; std::uint16_t u16 = 4;
		std::int32_t s32 = 5; std::uint32_t u32 = 6;
		std::int64_t s64 = 7; std::uint64_t u64 = 8;
		float f32 = 0.5f; double f64 = 1.5;
		drawScalar(s8); drawScalar(u8); drawScalar(s16); drawScalar(u16);
		drawScalar(s32); drawScalar(u32); drawScalar(s64); drawScalar(u64);
		drawScalar(f32); drawScalar(f64);
	});
}

TEST(Wg2Component, InputScalarStepInvokesOnChange) {
	Harness h;
	int value = 4;
	int calls = 0;
	int observed = 0;
	InputInt<Id("step")> input;
	input.value = &value;
	input.format = "%04d";
	input.onChange = [&](const int& current) {
		++calls;
		observed = current;
	};
	const Rect bounds{20.0f, 20.0f, 200.0f, 24.0f};
	auto body = [&] { layout(input, bounds); };

	float plusX = 0.0f, centerY = 0.0f;
	h.inFrame([&] {
		body();
		plusX = bounds.x + bounds.w - backend::GetFrameHeight() * 0.5f;
		centerY = bounds.y + backend::GetFrameHeight() * 0.5f;
	});
	h.click(plusX, centerY, body);

	EXPECT_EQ(value, 5);
	EXPECT_EQ(calls, 1);
	EXPECT_EQ(observed, 5);
}

TEST(Wg2Component, InputScalarDoesNotNotifyWhenSaturationKeepsValue) {
	Harness h;
	int value = std::numeric_limits<int>::max();
	int calls = 0;
	InputInt<Id("saturated")> input;
	input.value = &value;
	input.onChange = [&](const int&) { ++calls; };
	const Rect bounds{20.0f, 20.0f, 200.0f, 24.0f};
	auto body = [&] { layout(input, bounds); };

	float plusX = 0.0f, centerY = 0.0f;
	h.inFrame([&] {
		body();
		plusX = bounds.x + bounds.w - backend::GetFrameHeight() * 0.5f;
		centerY = bounds.y + backend::GetFrameHeight() * 0.5f;
	});
	h.click(plusX, centerY, body);

	EXPECT_EQ(value, std::numeric_limits<int>::max());
	EXPECT_EQ(calls, 0);
}

// 编辑回调只暴露 TextEditData（缓冲/光标/选区），不再提供原生事件 flag/字符：
// 这里验证「回调接入 + 标志位过滤（CharsNoBlank）+ onChange 上报」同一条链路。
TEST(Wg2Component, InputTextSupportsHintFlagsCallbackAndChange) {
	Harness h;
	InputText<Id("fixed-features"), 16> input;
	input.placeholder = "filtered";
	input.flags = inputtextflags::CharsNoBlank | inputtextflags::CallbackCharFilter;
	int callbackCalls = 0;
	input.callback = [&](TextEditData*) {
		++callbackCalls;
		return 0;   // 0 = 未处理：不拦截字符
	};
	int changes = 0;
	std::string observed;
	input.onChange = [&](const std::string& value) { ++changes; observed = value; };
	auto body = [&] { layout(input, Rect{20.0f, 20.0f, 240.0f, 26.0f}); };

	h.click(40.0f, 30.0f, body);
	h.typeText("A B");   // 空格被 CharsNoBlank 过滤
	h.inFrame(body);

	EXPECT_STREQ(input.c_str(), "AB");
	EXPECT_EQ(changes, 1);
	EXPECT_EQ(observed, "AB");
	EXPECT_GT(callbackCalls, 0);
}

TEST(Wg2Component, InputTextStringGrowsBeyondInitialCapacity) {
	Harness h;
	InputTextString<Id("dynamic-text")> input;
	input.placeholder = "long text";
	int changes = 0;
	input.onChange = [&](const std::string&) { ++changes; };
	auto body = [&] { layout(input, Rect{20.0f, 20.0f, 240.0f, 26.0f}); };
	const std::string longText(160, 'x');

	h.click(40.0f, 30.0f, body);
	h.typeText(longText.c_str());
	h.inFrame(body);

	EXPECT_EQ(input.text, longText);
	EXPECT_EQ(changes, 1);
}

// 多行输入的编辑回调同样只暴露 TextEditData：验证回调接入与 onChange 上报。
TEST(Wg2Component, MultilineInputSupportsCallbackAndChange) {
	Harness h;
	InputTextMultiline<Id("multiline-features"), 16> input;
	input.flags = inputtextflags::CallbackCharFilter;
	int callbackCalls = 0;
	input.callback = [&](TextEditData*) {
		++callbackCalls;
		return 0;   // 0 = 未处理：不拦截字符
	};
	int changes = 0;
	input.onChange = [&](const std::string&) { ++changes; };
	auto body = [&] { layout(input, Rect{20.0f, 20.0f, 240.0f, 80.0f}); };

	h.click(40.0f, 30.0f, body);
	h.typeText("CD");
	h.inFrame(body);

	EXPECT_STREQ(input.c_str(), "CD");
	EXPECT_EQ(changes, 1);
	EXPECT_GT(callbackCalls, 0);
}

TEST(Wg2Component, ListBoxHintUsesDefaultVisibleRows) {
	Harness h;
	std::array<const char*, 100> items;
	items.fill("row");
	int selected = 0;
	ListBox<Id("many-items")> list;
	list.name = "many";
	list.items = items.data();
	list.count = static_cast<int>(items.size());
	list.current = &selected;

	h.inFrame([&] {
		const float line = backend::GetTextLineHeightWithSpacing();
		const float framePad = backend::Style().framePadding.y * 2.0f;
		// 100 项不再按 100 行算：与原生 ListBox 一致，缺省只显示 7 行（+0.25 行滚动缝）
		const Size s = list.hint(Size{200.0f, 0.0f});
		EXPECT_LT(s.h, line * 20.0f);
		EXPECT_NEAR(s.h, line * 7.25f + framePad, 1.0f);
		layout(list, Rect{10.0f, 10.0f, 220.0f, 100.0f});
		list.heightInItems = 3;   // 显式行数参与 hint
		EXPECT_NEAR(list.hint(Size{200.0f, 0.0f}).h, line * 3.25f + framePad, 1.0f);
	});
}

TEST(Wg2Component, InputIdleAndRejectedTextDoNotNotify) {
	Harness h;
	InputTextString<"filtered-dynamic"> input;
	input.setText(std::string(4096, '1'));
	input.flags = inputtextflags::CharsDecimal;
	int changes{};
	input.onChange = [&](const std::string&) { ++changes; };
	auto draw = [&] { layout(input, {20, 20, 280, 30}); };
	h.click(40, 28, draw);
	h.typeText("xyz");
	h.inFrame(draw);
	for (int i = 0; i < 4; ++i) h.inFrame(draw);
	EXPECT_EQ(changes, 0);
	h.typeText("7");
	h.inFrame(draw);
	h.inFrame(draw);
	EXPECT_EQ(changes, 1);
}
