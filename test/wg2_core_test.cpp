#include <gtest/gtest.h>

#include <imgui_mk/ui/wg2/mount.h>
#include "wg2_test_harness.h"

// 第 0 层 · 基础类型：编译期字符串 ID、字符串路径访问、尺寸策略

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Core, FixedStringLiteralCreatesComparableId) {
	constexpr auto a = Id("save");
	constexpr auto b = Id("save");
	constexpr auto c = Id("cancel");
	EXPECT_EQ(a, b);
	EXPECT_NE(a, c);
	EXPECT_EQ(a.size, 4u);
	EXPECT_EQ(c.size, 6u);
	// 括号包住模板实参：宏按逗号切参数，模板实参里的逗号必须躲进括号
	EXPECT_TRUE((fixed_equal<Id("save"), Id("save")>()));
	EXPECT_FALSE((fixed_equal<Id("save"), Id("cancel")>()));
}

TEST(Wg2Core, StringPathReplacesNumericChildIndex) {
	VBox<Id("root"),
		HBox<Id("bar"), wg2test::RectProbe<Id("save")>, wg2test::RectProbe<Id("cancel")>>,
		wg2test::RectProbe<Id("status")>>
		root;

	root.at<Id("bar"), Id("save")>().w = 11.0f;
	root.at<Id("bar"), Id("cancel")>().w = 22.0f;
	root.at<Id("status")>().w = 33.0f;

	// 字符串路径与数字下标等价
	EXPECT_FLOAT_EQ(root.child<0>().child<0>().w, 11.0f);
	EXPECT_FLOAT_EQ(root.child<0>().child<1>().w, 22.0f);
	EXPECT_FLOAT_EQ(root.child<1>().w, 33.0f);
}

TEST(Wg2Core, PolicyKindsGateGrowShrinkAndExpand) {
	const Policy preferred{};
	EXPECT_TRUE(preferred.canGrow(Policy::Preferred));
	EXPECT_TRUE(preferred.canShrink(Policy::Preferred));
	EXPECT_FALSE(preferred.wantsExpand(Policy::Preferred));

	const Policy fixed{Policy::Fixed, Policy::Fixed};
	EXPECT_FALSE(fixed.canGrow(Policy::Fixed));
	EXPECT_FALSE(fixed.canShrink(Policy::Fixed));

	const Policy expanding{Policy::Preferred, Policy::Expanding};
	EXPECT_TRUE(expanding.wantsExpand(Policy::Expanding));
}

namespace {

// 不带 state 成员的控件：状态由引擎按控件地址登记（widgetChrome）
struct StatelessProbe {
	static constexpr auto id = Id("stateless");
	Size hint(const Size&) const { return Size{10.0f, 10.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {}
};

} // namespace

TEST(Wg2Core, StatelessWidgetGetsEngineChrome) {
	StatelessProbe probe;
	EXPECT_TRUE(widgetChrome(probe).visible);   // 引擎给默认状态

	setStretch(probe, 2.0f);
	setFixedSize(probe, 40.0f, 24.0f);
	setEnabled(probe, false);
	setVisible(probe, false);

	EXPECT_FALSE(widgetChrome(probe).shown());
	EXPECT_FALSE(widgetChrome(probe).enabled);
	EXPECT_FLOAT_EQ(widgetChrome(probe).stretch, 2.0f);
	EXPECT_FLOAT_EQ(sizeOf(probe).fixedW, 40.0f);
	EXPECT_FLOAT_EQ(sizeOf(probe).fixedH, 24.0f);

	StatelessProbe other;   // 按控件地址登记：实例之间互不影响
	EXPECT_TRUE(widgetChrome(other).visible);
	EXPECT_FLOAT_EQ(widgetChrome(other).stretch, 0.0f);
}

TEST(Wg2Core, LayoutReadsEngineStateForStatelessWidget) {
	Harness h;
	HBox<Id("row"), StatelessProbe> row;
	auto& probe = row.at<Id("stateless")>();

	float shownW = 0.0f, hiddenW = 0.0f;
	h.inFrame([&] { shownW = row.hint(Size{200.0f, 100.0f}).w; });
	setVisible(probe, false);
	h.inFrame([&] { hiddenW = row.hint(Size{200.0f, 100.0f}).w; });

	EXPECT_FLOAT_EQ(shownW - hiddenW, 10.0f);   // 隐藏后不再占位（探测控件的宽度）
}

TEST(Wg2Core, AttachRecordsParent) {
	HBox<Id("row"), StatelessProbe> row;
	int host = 0;   // 扮演主窗口/父组件

	Mk::wg2::attach(row, host);

	EXPECT_EQ(parentOf(row), static_cast<const void*>(&host));   // root 的父 = 宿主
}

TEST(Wg2Core, FontsFallBackToContextDefault) {
	Harness h;
	EXPECT_EQ(defaultFont(), ImGui::GetIO().FontDefault);   // 未注册 → 上下文默认（可能为空）
	EXPECT_EQ(monoFont(), defaultFont());                    // 等宽字体回退默认界面字体
}

TEST(Wg2Core, MonoFontProviderOverridesDefault) {
	Harness h;
	ImFont* base = ImGui::GetIO().Fonts->Fonts[0];

	setMonoFontProvider([] { return static_cast<ImFont*>(nullptr); });
	EXPECT_EQ(monoFont(), defaultFont());   // provider 还没烘焙出句柄 → 回退

	setMonoFontProvider([base] { return base; });
	EXPECT_EQ(monoFont(), base);            // provider 给出字体就用它

	clearFonts();
	EXPECT_EQ(monoFont(), defaultFont());
}

TEST(Wg2Core, DefaultTextureIsOfflineSafeAndOverridable) {
	Harness h;   // 无渲染后端
	EXPECT_EQ(defaultTexture(), ImTextureID{});   // 不触碰 GL，返回空
	EXPECT_EQ(textureOr(0), ImTextureID{});

	const ImTextureID mine = (ImTextureID)(intptr_t)7;
	setDefaultTexture(mine);                       // 应用可覆盖引擎默认值
	EXPECT_EQ(textureOr(0), mine);
	EXPECT_EQ(textureOr((ImTextureID)(intptr_t)3), (ImTextureID)(intptr_t)3);   // 自己设了用自己的

	clearTextures();
	EXPECT_EQ(defaultTexture(), ImTextureID{});
}

TEST(Wg2Core, ItemStateTracksButtonActivationAndBounds) {
	Harness h;
	Button<Id("state-button")> button;
	button.label = "OK";
	const Rect bounds{20.0f, 20.0f, 120.0f, 28.0f};
	auto body = [&] { layout(button, bounds); };

	h.inFrame(body);
	const ItemState initial = itemStateOf(button);
	EXPECT_TRUE(initial.visible);
	EXPECT_NE(initial.id, 0u);
	EXPECT_FLOAT_EQ(initial.rect.x, bounds.x);
	EXPECT_FLOAT_EQ(initial.rect.y, bounds.y);
	EXPECT_GT(initial.rect.w, 0.0f);
	EXPECT_GT(initial.rect.h, 0.0f);

	h.mouseTo(30.0f, 30.0f);
	h.inFrame(body);
	EXPECT_TRUE(itemStateOf(button).hovered);

	h.mouseDown();
	h.inFrame(body);
	EXPECT_TRUE(itemStateOf(button).active);
	EXPECT_TRUE(wasActivated(button));

	h.mouseUp();
	h.inFrame(body);
	EXPECT_TRUE(wasDeactivated(button));

	setVisible(button, false);
	h.inFrame(body);
	EXPECT_FALSE(itemStateOf(button).visible);
	EXPECT_FALSE(itemStateOf(button).hovered);
	EXPECT_EQ(itemStateOf(button).id, 0u);
}

TEST(Wg2Core, ItemStateTracksTextEditAndDeactivation) {
	Harness h;
	h.io().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	InputText<Id("state-input"), 32> input;
	input.setName("A");
	Button<Id("other-button")> other;
	other.label = "Other";
	const Rect bounds{20.0f, 20.0f, 220.0f, 26.0f};
	auto body = [&] {
		layout(input, bounds);
		layout(other, Rect{20.0f, 60.0f, 100.0f, 26.0f});
	};

	h.click(40.0f, 30.0f, body);
	h.typeText("B");
	h.inFrame(body);
	EXPECT_TRUE(wasEdited(input));
	EXPECT_STREQ(input.c_str(), "AB");

	h.mouseTo(40.0f, 70.0f);
	h.inFrame(body);
	h.mouseDown();
	h.inFrame(body);
	EXPECT_TRUE(wasDeactivated(input));
	EXPECT_TRUE(wasDeactivatedAfterEdit(input));
	h.mouseUp();
	h.inFrame(body);
}
// ImGui ID 来自编译期 Id，而不是对象地址：控件搬移/整树拷贝后 ID 不变
TEST(Wg2Core, ImGuiIdComesFromCompileTimeIdNotAddress) {
	Harness h;
	using Root = VBox<Id("idRoot"), Label<Id("idLabel")>, Button<Id("idButton")>>;
	Root a;
	h.inFrame([&] { layout(a, Rect{0.0f, 0.0f, 200.0f, 100.0f}); });
	const ImGuiID idA = itemStateOf(a.at<Id("idButton")>()).id;
	ASSERT_NE(idA, 0u);

	Root b = std::move(a);   // 对象地址变了，编译期 Id 不变
	h.inFrame([&] { layout(b, Rect{0.0f, 0.0f, 200.0f, 100.0f}); });
	EXPECT_EQ(itemStateOf(b.at<Id("idButton")>()).id, idA);

	Root c = b;              // 拷贝同理
	h.inFrame([&] { layout(c, Rect{0.0f, 0.0f, 200.0f, 100.0f}); });
	EXPECT_EQ(itemStateOf(c.at<Id("idButton")>()).id, idA);
}
// 默认纹理：窗口关闭时只回收引擎自建纹理，应用覆盖的纹理不删
TEST(Wg2Core, DefaultTextureReleaseRespectsOwnership) {
	Harness h;
	setDefaultTexture(static_cast<ImTextureID>(1234));
	EXPECT_EQ(defaultTexture(), static_cast<ImTextureID>(1234));   // 应用覆盖值
	Mk::wg2::releaseDefaultTexture(ImGui::GetCurrentContext());      // owned=false：不调用 GL 删除
	EXPECT_EQ(defaultTexture(), ImTextureID{});                      // 离线无后端 → 回退 0
	clearTextures();
}

// 等宽字体 provider 按上下文登记，可定向清理
TEST(Wg2Core, MonoFontProviderIsScopedAndClearable) {
	Harness h;
	ImFont* base = h.io().Fonts->Fonts[0];
	setMonoFontProvider([base] { return base; });
	EXPECT_EQ(monoFont(), base);
	clearMonoFontProvider(ImGui::GetCurrentContext());
	EXPECT_NE(monoFont(), base);   // 回退默认界面字体（测试夹具未设 FontDefault → 空）
	clearFonts();
}
