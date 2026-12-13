module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第 0 层 · 基础类型：编译期字符串 ID、字符串路径访问、尺寸策略

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Properties, InputBuffersAreReadOnlyAndCompareStoredText) {
	InputText<"short", 5> field;
	static_assert(std::same_as<decltype(field.buf.data()), const char*>);
	static_assert(std::same_as<decltype(field.buf[0]), const char&>);
	detail::TreeBinding binding;
	BorrowedWidget::of(field).bindFn(&field, nullptr, binding);
	auto& node = widgetChrome(field);
	field.setText("abcd1");
	EXPECT_STREQ(field.c_str(), "abcd");
	EXPECT_EQ(node.dirty, Mk::Dirty::Paint);
	node.dirty = Mk::Dirty::None;
	field.setText("abcd2");
	EXPECT_EQ(node.dirty, Mk::Dirty::None);
	field.buf = std::array{'b', 'c', 'd', 'e', 'f'};
	EXPECT_STREQ(field.c_str(), "bcde");
	EXPECT_EQ(node.dirty, Mk::Dirty::Paint);
	binding.reset();
	node.dirty = Mk::Dirty::None;
	field.setText("new");
	EXPECT_EQ(node.dirty, Mk::Dirty::None);
}

TEST(Wg2Properties, SizesAndStylesReadWithoutAllocationAndCommitOnce) {
	Label<"title"> title;
	auto& node = widgetChrome(title);
	static_assert(std::same_as<decltype(sizeOf(title)), const SizeOverrides&>);
	static_assert(std::same_as<decltype(styleOf(title)), const WidgetStyle&>);
	EXPECT_TRUE(styleOf(title).empty());
	EXPECT_LT(sizeOf(title).fixedH, 0);
	clearStyle(title);
	setVisibleFn(title, {});
	EXPECT_FALSE(node.hasCold());
	EXPECT_EQ(node.dirty, Mk::Dirty::None);
	setStyle(title, {.rounding = 4.f});
	EXPECT_EQ(node.dirty, Mk::Dirty::Paint);
	node.dirty = Mk::Dirty::None;
	auto style = styleOf(title);
	setStyle(title, style);
	EXPECT_EQ(node.dirty, Mk::Dirty::None);
	style.spacing = Vec2{5.f, 3.f};
	setStyle(title, style);
	EXPECT_EQ(node.version, 1u);
	setSizeOverrides(title, {.minW = 10.f, .fixedHEm = 2.f});
	setSizeOverrides(title, sizeOf(title));
	EXPECT_EQ(node.version, 2u);
	EXPECT_THROW(setSizeOverrides(title, {.minWEm = 6.f, .maxWEm = 3.f}), std::invalid_argument);
	EXPECT_EQ(sizeOf(title).fixedHEm, 2.f);
	EXPECT_EQ(node.version, 2u);
}

TEST(Wg2Properties, LayoutUsesUpdatedStyleAndRestoresHostSettings) {
	Harness h;
	Button<"button"> button{"abc"};
	h.inFrame([&] {
		detail::LayoutScope scope;
		const auto initial = hintOf(button, {});
		const auto pad = backend::Style().framePadding;
		setStyle(button, {.padding = Vec2{pad.x + 5.f, pad.y + 2.f}});
		const auto measured = hintOf(button, {});
		EXPECT_FLOAT_EQ(measured.w, initial.w + 10.f);
		EXPECT_FLOAT_EQ(measured.h, initial.h + 4.f);
		EXPECT_EQ(backend::Style().framePadding, pad);
		clearStyle(button);
		EXPECT_EQ(hintOf(button, {}), initial);
	});
}

TEST(Wg2Properties, CallbackIdentityResourceAndPointerRebinding) {
	ProgressBar<"status", float> progress;
	detail::TreeBinding binding;
	BorrowedWidget::of(progress).bindFn(&progress, nullptr, binding);
	auto& node = widgetChrome(progress);
	float first{}, second{};
	setResource(progress, &first);
	const auto before = node.version;
	setResource(progress, &first);
	EXPECT_EQ(before, node.version);
	setResource(progress, &second);
	EXPECT_EQ(before + 1, node.version);
	progress.fraction = &first;
	auto provider = +[] { return .5f; };
	progress.fractionFn = provider;
	node.dirty = Mk::Dirty::None;
	progress.fractionFn = provider;
	progress.fraction = &first;
	EXPECT_EQ(node.dirty, Mk::Dirty::None);
	progress.fraction = &second;
	EXPECT_EQ(node.dirty, Mk::Dirty::Paint);
	binding.reset();
	EXPECT_EQ(progress.resource(), nullptr);
}

TEST(Wg2Properties, StructuralEditStopsAtFixedContainerAndCopiesDetach) {
	using Sheet = Table<"table">;
	VBox<"outer", VBox<"fixed", Sheet>> tree;
	auto& fixed = tree.at<"fixed">();
	auto& table = fixed.at<"table">();
	static_assert(std::same_as<decltype(table.columns[0]), const Sheet::Column&>);
	detail::TreeBinding binding;
	BorrowedWidget::of(tree).bindFn(&tree, nullptr, binding);
	setFixedSize(fixed, 300, 180);
	const auto outer = widgetChrome(tree).version;
	const auto before = widgetChrome(fixed).version;
	table.columns.push_back({"Price"});
	EXPECT_NE(std::to_underlying(widgetChrome(table).dirty) & std::to_underlying(Mk::Dirty::Structure), 0);
	EXPECT_EQ(widgetChrome(fixed).version, before + 1);
	EXPECT_EQ(widgetChrome(tree).version, outer);
	auto columns = table.columns;
	table.columns = columns;
	columns.clear();
	EXPECT_EQ(widgetChrome(fixed).version, before + 1);
	auto next = table.columns.get();
	next[0].width = 120.f;
	table.columns = std::move(next);
	EXPECT_EQ(widgetChrome(fixed).version, before + 2);
	setFixedSize(fixed, 310, 180);
	EXPECT_GT(widgetChrome(tree).version, outer);
	binding.reset();
}

TEST(Wg2Properties, ProvidersShareOneSnapshotWithoutWritingBack) {
	Harness h;
	LabelText<"label"> label;
	EllipsisLabel<"short"> clip;
	label.value = "fallback";
	clip.text = "original";
	int a{}, b{};
	label.valueFn = [&] { return std::to_string(++a); };
	clip.valueFn = [&] { return std::to_string(++b); };
	detail::TreeBinding binding;
	BorrowedWidget::of(label).bindFn(&label, nullptr, binding);
	BorrowedWidget::of(clip).bindFn(&clip, nullptr, binding);
	for (int i = 1; i <= 2; ++i) {
		h.inFrame([&] {
			detail::LayoutScope scope;
			label.hint({200.f, 20.f});
			clip.hint({200.f, 20.f});
			label.draw({0.f, 0.f, 200.f, 20.f});
			clip.draw({0.f, 20.f, 200.f, 20.f});
		});
		EXPECT_EQ(a, i);
		EXPECT_EQ(b, i);
		EXPECT_EQ(widgetChrome(label).dirty, Mk::Dirty::None);
		EXPECT_EQ(widgetChrome(clip).dirty, Mk::Dirty::None);
	}
	EXPECT_EQ(label.value, "fallback");
	EXPECT_EQ(clip.text, "original");
	binding.reset();
}

TEST(Wg2Properties, NavigationAndDockingSkipRepeatedChanges) {
	NavTree<"nav"> nav;
	detail::TreeBinding binding;
	BorrowedWidget::of(nav).bindFn(&nav, nullptr, binding);
	nav.addGroup("Group");
	nav.addPage("Page");
	const auto initial = widgetChrome(nav).version;
	nav.setExpanded(0, false);
	nav.setExpanded(0, false);
	EXPECT_EQ(widgetChrome(nav).version, initial + 1);
	binding.reset();

	DockSpace dock;
	dock.addPanel("A", {});
	dock.addPanel("B", {});
	auto before = widgetChrome(dock).version;
	dock.selectPanel(1);
	dock.selectPanel(1);
	dock.renamePanel(1, "B", "");
	EXPECT_EQ(widgetChrome(dock).version, before + 1);
	dock.renamePanel(1, "Updated", "stable");
	EXPECT_EQ(widgetChrome(dock).version, before + 2);
}

TEST(Wg2Core, DynamicBindingInvalidatesRecycledSlots) {
	RuntimeList<"list"> list;
	detail::TreeBinding binding;
	auto a = std::make_unique<Label<"a">>();
	auto* label = a.get();
	auto row = AnyWidget::own(std::move(a));
	row.idname = "first";
	list.add(std::move(row));
	BorrowedWidget::of(list).bindFn(&list, nullptr, binding);
	auto id = list.findById("first")->nodeId();
	EXPECT_TRUE(id);
	EXPECT_EQ(parentOf(*label), &list);
	EXPECT_EQ(list.find(id), list.findById("first"));
	list.removeAt(0);
	auto b = std::make_unique<Label<"b">>();
	auto* second = b.get();
	auto next = AnyWidget::own(std::move(b));
	next.idname = "other";
	list.add(std::move(next));
	EXPECT_FALSE(list.find(id));
	EXPECT_EQ(list.findById("other")->nodeId().slot, id.slot);
	EXPECT_EQ(parentOf(*second), &list);
	int visits{};
	nodeOf(list).visitChildren([&](Mk::NodeView child) { ++visits; EXPECT_EQ(child.address(), second); });
	EXPECT_EQ(visits, 1);
	binding.reset();
	EXPECT_FALSE(nodeOf(*second));
}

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

// 业务上无状态的控件：引擎状态仍由内嵌槽承载（widgetChrome 直取，无全局表）
struct StatelessProbe {
	static constexpr auto id = Id("stateless");
	Size hint(const Size&) const { return Size{10.0f, 10.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {}
	ChromeSlot chromeSlot{};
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

	StatelessProbe other;   // 状态在各自对象里：实例之间互不影响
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

TEST(Wg2Core, TreeAttachmentRecordsParent) {
	HBox<Id("row"), StatelessProbe> row;
	detail::TreeBinding binding;
	auto borrowed = BorrowedWidget::of(row);
	borrowed.bindFn(&row, nullptr, binding);
	auto& leaf = row.at<"stateless">();
	EXPECT_EQ(parentOf(leaf), &row);
	EXPECT_FALSE(widgetChrome(leaf).hasCold());
	detail::TreeBinding other;
	EXPECT_THROW(borrowed.bindFn(&row, nullptr, other), std::invalid_argument);
	binding.reset();
	EXPECT_FALSE(nodeOf(leaf));
}

TEST(Wg2Core, FontsFallBackToContextDefault) {
	Harness h;
	EXPECT_EQ(defaultFont(), wg2test::defaultFontHandle());   // 未注册 → 上下文默认（可能为空）
	EXPECT_EQ(monoFont(), defaultFont());                     // 等宽字体回退默认界面字体
}

TEST(Wg2Core, MonoFontProviderOverridesDefault) {
	Harness h;
	const FontHandle base = h.font(0);

	setMonoFontProvider([] { return FontHandle{}; });
	EXPECT_EQ(monoFont(), defaultFont());   // provider 还没烘焙出句柄 → 回退

	setMonoFontProvider([base] { return base; });
	EXPECT_EQ(monoFont(), base);            // provider 给出字体就用它

	clearFonts();
	EXPECT_EQ(monoFont(), defaultFont());
}

TEST(Wg2Core, DefaultTextureIsOfflineSafeAndOverridable) {
	Harness h;   // 无渲染后端
	EXPECT_EQ(defaultTexture(), TextureHandle{});   // 不触碰 GL，返回空
	EXPECT_EQ(textureOr(TextureHandle{}), TextureHandle{});

	const TextureHandle mine{7};
	setDefaultTexture(mine);                        // 应用可覆盖引擎默认值
	EXPECT_EQ(textureOr(TextureHandle{}), mine);
	EXPECT_EQ(textureOr(TextureHandle{3}), TextureHandle{3});   // 自己设了用自己的

	clearTextures();
	EXPECT_EQ(defaultTexture(), TextureHandle{});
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
	h.enableKeyboardNav();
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
// 原生 item ID 来自编译期 Id，而不是对象地址：控件搬移/整树拷贝后 ID 不变
TEST(Wg2Core, ItemIdComesFromCompileTimeIdNotAddress) {
	Harness h;
	using Root = VBox<Id("idRoot"), Label<Id("idLabel")>, Button<Id("idButton")>>;
	Root a;
	h.inFrame([&] { layout(a, Rect{0.0f, 0.0f, 200.0f, 100.0f}); });
	const std::uint64_t idA = itemStateOf(a.at<Id("idButton")>()).id;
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
	setDefaultTexture(TextureHandle{1234});
	EXPECT_EQ(defaultTexture(), TextureHandle{1234});   // 应用覆盖值
	Mk::wg2::releaseDefaultTexture(Mk::wg2::backend::GetCurrentContext());   // owned=false：不调用 GL 删除
	EXPECT_EQ(defaultTexture(), TextureHandle{});       // 离线无后端 → 回退 0
	clearTextures();
}

// 等宽字体 provider 按上下文登记，可定向清理
TEST(Wg2Core, MonoFontProviderIsScopedAndClearable) {
	Harness h;
	const FontHandle base = h.font(0);
	setMonoFontProvider([base] { return base; });
	EXPECT_EQ(monoFont(), base);
	clearMonoFontProvider(Mk::wg2::backend::GetCurrentContext());
	EXPECT_NE(monoFont(), base);   // 回退默认界面字体（测试夹具未设 FontDefault → 空）
	clearFonts();
}

// ============ 续帧请求（事件驱动渲染的动画续帧机制）============

// 计数语义：累计后一次性取走并清零，避免同一请求被重复消费
TEST(Wg2Core, FrameRequestIsCountedAndConsumedOnce) {
	consumeFrameRequests();                       // 清掉其它用例可能遗留的计数
	EXPECT_EQ(consumeFrameRequests(), 0);

	requestFrame();
	requestFrame();
	EXPECT_EQ(consumeFrameRequests(), 2);         // 累计后一次性取走
	EXPECT_EQ(consumeFrameRequests(), 0);         // 已清零：不会重复续帧
}

// ============ 几何缓存（方案 B）============
//
// 新框架不向用例暴露原生绘制列表：缓存录制的白盒断言改为通过框架自己的录制入口
// （detail::beginGeometryRecord / endGeometryRecord，就是框架录制缓存时用的那对函数）
// 在当前帧内截取同一段顶点/索引范围，再对截取结果做逐顶点比较。
// 语义等价于旧测试直接读绘制列表的顶点/索引缓冲。

namespace {

struct CapturedGeometry {
	std::vector<DrawVertex> vtx;
	std::vector<DrawIndex> idx;
	bool valid = false;
};

// 在帧内执行 body，并截取 body 提交到当前窗口绘制列表的顶点/索引范围
CapturedGeometry captureDraw(const std::function<void()>& body, const Rect& rect) {
	CachedGeometry cache;
	detail::beginGeometryRecord(cache);
	body();
	detail::endGeometryRecord(cache, 1, rect);
	return CapturedGeometry{cache.vtx, cache.idx, !cache.vtx.empty()};
}

void expectSameVertices(const std::vector<DrawVertex>& a, const std::vector<DrawVertex>& b) {
	ASSERT_EQ(a.size(), b.size());
	for (std::size_t i = 0; i < a.size(); ++i) {
		EXPECT_FLOAT_EQ(a[i].pos.x, b[i].pos.x) << "vertex " << i;
		EXPECT_FLOAT_EQ(a[i].pos.y, b[i].pos.y) << "vertex " << i;
		EXPECT_FLOAT_EQ(a[i].uv.x, b[i].uv.x) << "vertex " << i;
		EXPECT_FLOAT_EQ(a[i].uv.y, b[i].uv.y) << "vertex " << i;
		EXPECT_EQ(a[i].col, b[i].col) << "vertex " << i;
	}
}

void expectSameIndices(const std::vector<DrawIndex>& a, const std::vector<DrawIndex>& b) {
	ASSERT_EQ(a.size(), b.size());
	for (std::size_t i = 0; i < a.size(); ++i) {
		EXPECT_EQ(a[i], b[i]) << "index " << i;
	}
}

} // namespace

// 静态文本控件第二帧起回放几何；回放时仍提交 item，所以 hover 与正常绘制一致
TEST(Wg2Core, GeometryCacheReplaysStaticTextAndKeepsHover) {
	Harness h;
	Label<Id("cachedLabel")> label;
	label.text = "缓存标签";
	const Rect r{0.0f, 0.0f, 200.0f, 30.0f};

	Mk::wg2::detail::cacheHits() = 0;
	Mk::wg2::detail::cacheMisses() = 0;

	h.inFrame([&] { layout(label, r); });            // 第 1 帧：录制
	EXPECT_EQ(Mk::wg2::detail::cacheMisses(), 1u);
	EXPECT_EQ(Mk::wg2::detail::cacheHits(), 0u);

	h.inFrame([&] { layout(label, r); });            // 第 2 帧：回放
	EXPECT_EQ(Mk::wg2::detail::cacheHits(), 1u);
	EXPECT_EQ(Mk::wg2::detail::cacheMisses(), 1u);

	// 回放帧也要有正确的 item 状态（否则 hover / 工具提示 / 点击全失效）
	h.mouseTo(20.0f, 10.0f);
	h.inFrame([&] { layout(label, r); });
	EXPECT_TRUE(itemStateOf(label).hovered);
	EXPECT_EQ(Mk::wg2::detail::cacheHits(), 2u);

	// 文案变化：签名变了，必须重录
	label.text = "改过的标签";
	h.inFrame([&] { layout(label, r); });
	EXPECT_EQ(Mk::wg2::detail::cacheMisses(), 2u);

	// 尺寸变化：文本可能重排，必须重录
	h.inFrame([&] { layout(label, Rect{0.0f, 0.0f, 120.0f, 30.0f}); });
	EXPECT_EQ(Mk::wg2::detail::cacheMisses(), 3u);
}

TEST(Wg2Core, GeometryCacheReplayBindsCurrentAtlasTexture) {
	Harness h;
	Label<Id("cachedAtlas")> label("Atlas glyphs");
	const Rect r{10.0f, 20.0f, 200.0f, 30.0f};
	const auto hits = detail::cacheHits();
	h.inFrame([&] {
		layout(label, r);
		EXPECT_EQ(wg2test::lastDrawTextureId(), 1u);
	});

	// 模拟后端给同一图集纹理重新分配 GPU ID，UV 仍然有效。
	wg2test::setAtlasTextureId(42);
	h.inFrame([&] {
		layout(label, r);
		EXPECT_EQ(wg2test::lastDrawTextureId(), 42u);
	});
	EXPECT_EQ(detail::cacheHits(), hits + 1);
}

// 回放必须与正常绘制逐顶点一致（几何完全等价，才谈得上"无视觉回归"）
TEST(Wg2Core, GeometryCacheReplayProducesIdenticalVertices) {
	Harness h;
	Label<Id("vtxLabel")> label;
	label.text = "顶点一致";
	const Rect r{10.0f, 20.0f, 200.0f, 30.0f};

	CapturedGeometry recorded;
	h.inFrame([&] {   // 第 1 帧：正常绘制并录制
		recorded = captureDraw([&] { layout(label, r); }, r);
	});
	CapturedGeometry replayed;
	h.inFrame([&] {   // 第 2 帧：回放
		replayed = captureDraw([&] { layout(label, r); }, r);
	});
	ASSERT_TRUE(recorded.valid);
	ASSERT_TRUE(replayed.valid);
	ASSERT_FALSE(recorded.vtx.empty());
	expectSameVertices(recorded.vtx, replayed.vtx);
	// 索引缓冲同样必须一致：索引错位不会让顶点比对失败，但画面上字会缺/错
	expectSameIndices(recorded.idx, replayed.idx);
}

// 回放后必须保持「顶点当前索引 == 顶点缓冲大小」的绘制列表不变量：
// 破坏它不会让"本控件"顶点出错，但会让同一绘制列表里后续所有控件全部画错。
// 这里用「回放帧 vs 强制重录帧逐顶点/逐索引一致」来验证：若回放算错顶点基址，
// 归一化后的索引会与重新录制帧错位。
TEST(Wg2Core, GeometryCacheKeepsDrawListInvariant) {
	Harness h;
	using Root = VBox<Id("invRoot"), Label<Id("invA")>, Label<Id("invB")>, Label<Id("invC")>>;
	Root root;
	root.at<Id("invA")>().text = "第一行";
	root.at<Id("invB")>().text = "第二行";
	root.at<Id("invC")>().text = "第三行";
	const Rect r{10.0f, 10.0f, 300.0f, 120.0f};
	Mk::wg2::detail::cacheHits() = 0;

	CapturedGeometry replay;
	for (int i = 0; i < 3; ++i) {   // 第 2/3 帧走回放路径
		h.inFrame([&] { replay = captureDraw([&] { layout(root, r); }, r); });
	}
	EXPECT_EQ(Mk::wg2::detail::cacheHits(), 6u);   // 后两帧各 3 个控件回放
	ASSERT_TRUE(replay.valid);
	// 索引必须留在本次提交的顶点范围内（顶点基址算错会越界/错位）
	for (std::size_t i = 0; i < replay.idx.size(); ++i) {
		EXPECT_LT(replay.idx[i], replay.vtx.size()) << "index " << i;
	}

	// 跳过缓存强制的重新录制帧：与回放帧逐顶点、逐索引一致
	Mk::wg2::detail::bumpCacheGeneration();
	CapturedGeometry fresh;
	h.inFrame([&] { fresh = captureDraw([&] { layout(root, r); }, r); });
	ASSERT_TRUE(fresh.valid);
	expectSameVertices(replay.vtx, fresh.vtx);
	expectSameIndices(replay.idx, fresh.idx);
}

// 运行时增删后，缓存回放帧必须与「强制重新录制帧」逐顶点一致。
// 做法：连续两帧（缓存已热）后调用 bumpCacheGeneration() 让下一帧全部重绘，
// 比较两帧的顶点缓冲——不一致说明回放的位置/几何算错了。
TEST(Wg2Core, GeometryCacheReplayMatchesFreshRedrawAfterRuntimeAdd) {
	Harness h;
	RuntimeGrid<Id("rtGrid")> grid;
	grid.cols = 2;
	grid.spacing = 6.0f;
	const Rect r{0.0f, 0.0f, 420.0f, 240.0f};

	auto addTile = [&](int i) {
		auto label = std::make_unique<Label<Id("rtTile")>>("卡片 " + std::to_string(i));
		AnyWidget any = AnyWidget::own(std::move(label));
		any.idname = "tile" + std::to_string(i);
		grid.add(std::move(any));
	};
	auto frame = [&] {
		CapturedGeometry cap;
		h.inFrame([&] {
			cap = captureDraw([&] { layout(grid, r); }, r);
			EXPECT_TRUE(cap.valid);
		});
		return cap;
	};

	addTile(1);
	frame();
	addTile(2);
	frame();
	addTile(3);
	frame();
	addTile(4);
	const CapturedGeometry replayed = frame();   // 第 4 帧：全部命中缓存

	Mk::wg2::detail::bumpCacheGeneration();      // 让下一帧全部重新录制
	const CapturedGeometry fresh = frame();

	ASSERT_TRUE(replayed.valid);
	ASSERT_TRUE(fresh.valid);
	expectSameVertices(replayed.vtx, fresh.vtx);
}

// 复现 gallery「布局·复杂动态」页的上下文：BeginChild（滚动子窗口）包住动态容器。
// 子窗口有自己的绘制列表，这里用 ChildRegion 的绘制回调进入子窗口内截取，
// 回放帧与强制重录帧的顶点必须一致——这是那页显示错乱的直接判据。
TEST(Wg2Core, GeometryCacheMatchesFreshRedrawInsideSubWindow) {
	Harness h;
	RuntimeGrid<Id("g")> grid;
	grid.cols = 2;
	grid.spacing = 6.0f;
	ChildRegion<Id("zone")> zone;
	zone.height = 160.0f;
	zone.border = true;
	const Rect r{0.0f, 0.0f, 420.0f, 220.0f};

	auto addTile = [&](int i) {
		auto label = std::make_unique<Label<Id("tile")>>("卡片 " + std::to_string(i));
		AnyWidget any = AnyWidget::own(std::move(label));
		any.idname = "tile" + std::to_string(i);
		grid.add(std::move(any));
	};
	auto frame = [&] {
		CapturedGeometry cap;
		zone.body = [&](const Vec2& inner) {
			cap = captureDraw([&] {
				const Vec2 avail = backend::GetContentRegionAvail();
				layout(grid, Rect{inner.x, inner.y, std::max(0.0f, avail.x), 220.0f});
			}, Rect{inner.x, inner.y, 1.0f, 1.0f});
			EXPECT_TRUE(cap.valid);
		};
		h.inFrame([&] { layout(zone, r); });
		return cap;
	};

	for (int i = 1; i <= 8; ++i) { addTile(i); frame(); }
	const CapturedGeometry replayed = frame();   // 全部命中

	Mk::wg2::detail::bumpCacheGeneration();
	const CapturedGeometry fresh = frame();

	ASSERT_TRUE(replayed.valid);
	ASSERT_TRUE(fresh.valid);
	ASSERT_EQ(replayed.vtx.size(), fresh.vtx.size());
	for (std::size_t i = 0; i < replayed.vtx.size(); ++i) {
		EXPECT_FLOAT_EQ(replayed.vtx[i].pos.x, fresh.vtx[i].pos.x) << "vertex " << i;
		EXPECT_FLOAT_EQ(replayed.vtx[i].pos.y, fresh.vtx[i].pos.y) << "vertex " << i;
	}
}

// 最贴近 gallery 的复现：按钮点击在**帧内** add（走 RuntimeGrid 的 pending 延迟路径），
// 然后比较「缓存回放帧」与「强制重录帧」的顶点。
TEST(Wg2Core, GeometryCacheMatchesFreshRedrawWithClickAddedTiles) {
	Harness h;
	using Bar  = HBox<Id("bar"), Button<Id("addTile")>>;
	using Grid = SubWindow<Id("zone"), RuntimeGrid<Id("g")>>;
	using Row  = HBox<Id("row"), Grid>;
	using Root = VBox<Id("root"), Label<Id("intro")>, Bar, Row>;
	Root root;
	root.at<Id("intro")>().text = "点击加卡片";
	int tiles = 0;
	root.at<Id("bar"), Id("addTile")>().label = "网格 +1";
	root.at<Id("bar"), Id("addTile")>().onClick = [&] {
		auto label = std::make_unique<Label<Id("tile")>>("卡片 " + std::to_string(++tiles));
		AnyWidget any = AnyWidget::own(std::move(label));
		any.idname = "tile" + std::to_string(tiles);
		root.at<Id("row"), Id("zone")>().child<0>().add(std::move(any));
	};
	root.at<Id("row"), Id("zone")>().height = 160.0f;
	root.at<Id("row"), Id("zone")>().child<0>().cols = 2;
	const Rect r{0.0f, 0.0f, 520.0f, 400.0f};
	auto body = [&] { layout(root, r); };

	auto frame = [&] {
		CapturedGeometry cap;
		h.inFrame([&] {
			cap = captureDraw(body, r);
			EXPECT_TRUE(cap.valid);
		});
		return cap;
	};

	h.inFrame(body);
	for (int k = 0; k < 6; ++k) {
		// 按钮位置由布局决定：直接按第一帧记录的位置点
		const ItemState st = itemStateOf(root.at<Id("bar"), Id("addTile")>());
		h.click(st.rect.x + st.rect.w * 0.5f, st.rect.y + st.rect.h * 0.5f, body);
		frame();
	}
	const CapturedGeometry replayed = frame();
	Mk::wg2::detail::bumpCacheGeneration();
	const CapturedGeometry fresh = frame();

	ASSERT_TRUE(replayed.valid);
	ASSERT_TRUE(fresh.valid);
	ASSERT_EQ(replayed.vtx.size(), fresh.vtx.size());
	for (std::size_t i = 0; i < replayed.vtx.size(); ++i) {
		EXPECT_FLOAT_EQ(replayed.vtx[i].pos.x, fresh.vtx[i].pos.x) << "vertex " << i;
		EXPECT_FLOAT_EQ(replayed.vtx[i].pos.y, fresh.vtx[i].pos.y) << "vertex " << i;
	}
}

// 回放必须维护子窗口的内容尺寸：否则滚动范围缩水，滚下去会被原生滚动夹回顶部。
TEST(Wg2Core, GeometryCacheKeepsChildScrollRange) {
	Harness h;
	std::vector<std::unique_ptr<Label<Id("row")>>> rows;
	for (int i = 0; i < 20; ++i) {
		rows.push_back(std::make_unique<Label<Id("row")>>("行 " + std::to_string(i)));
	}
	// GetScrollMaxY() 反映的是「上一帧 EndChild 时算出的内容尺寸」，
	// 所以每帧先读上一帧结果，再绘制本帧。
	auto frame = [&](float& scrollMax, const float* setScroll = nullptr) {
		h.inFrame([&] {
			backend::BeginChild("cache-scroll", Vec2(200.0f, 100.0f), childflags::Borders, 0);
			scrollMax = backend::GetScrollMaxY();
			if (setScroll) backend::SetScrollY(*setScroll);
			for (int i = 0; i < 20; ++i) {
				drawWidget(*rows[static_cast<std::size_t>(i)], Rect{0.0f, static_cast<float>(i) * 18.0f, 180.0f, 16.0f});
			}
			backend::EndChild();
		});
	};

	float ignored = 0.0f;
	frame(ignored);            // 建内容
	float recorded = 0.0f;
	frame(recorded);           // 读「录制帧」撑出的滚动范围
	float replayed = 0.0f;
	frame(replayed);           // 读「回放帧」撑出的滚动范围
	// 内容底边 = 最后一行顶 + 行高；滚动范围必须覆盖到它。
	// 少了 ItemSize 时，缓存控件不撑内容尺寸，RuntimeGrid 末尾的 SetCursorPos(saved)
	// 还会把光标复位到顶部 → max 直接塌成 0（表现为「滚下去弹回顶部」）。
	const float contentBottom = 19.0f * 18.0f + 16.0f;
	EXPECT_GE(recorded, contentBottom - 100.0f);
	EXPECT_FLOAT_EQ(replayed, recorded);

	// 滚到中间，再走一帧回放：滚动位置不能被夹回顶部
	const float scrollTarget = 60.0f;
	frame(ignored, &scrollTarget);
	float scrollY = -1.0f;
	h.inFrame([&] {
		backend::BeginChild("cache-scroll", Vec2(200.0f, 100.0f), childflags::Borders, 0);
		scrollY = backend::GetScrollY();
		for (int i = 0; i < 20; ++i) {
			drawWidget(*rows[static_cast<std::size_t>(i)], Rect{0.0f, static_cast<float>(i) * 18.0f, 180.0f, 16.0f});
		}
		backend::EndChild();
	});
	EXPECT_GT(scrollY, 0.0f);
}

// 动态文本（textFn）不参与缓存：内容每帧都可能变，缓存只会白算
TEST(Wg2Core, GeometryCacheSkipsDynamicText) {
	Harness h;
	Label<Id("dynLabel")> label;
	label.textFn = [] { return std::string("动态"); };
	const Rect r{0.0f, 0.0f, 200.0f, 30.0f};

	Mk::wg2::detail::cacheHits() = 0;
	Mk::wg2::detail::cacheMisses() = 0;
	h.inFrame([&] { layout(label, r); });
	h.inFrame([&] { layout(label, r); });
	EXPECT_EQ(Mk::wg2::detail::cacheHits(), 0u);
	EXPECT_EQ(Mk::wg2::detail::cacheMisses(), 0u);   // 没有签名 → 走普通绘制路径，不计数
}

// Spinner 是持续动画：每帧绘制都必须请求续帧，否则事件驱动下会停在半圈
TEST(Wg2Core, SpinnerRequestsContinuationFrame) {
	Harness h;
	Spinner<Id("spin")> spinner;
	consumeFrameRequests();
	h.inFrame([&] { layout(spinner, Rect{0.0f, 0.0f, 40.0f, 40.0f}); });
	EXPECT_GT(consumeFrameRequests(), 0);
}

// Toast 在存活期间需要持续出帧（过期/淡出），清空后不再请求
TEST(Wg2Core, ToastRequestsFramesOnlyWhileAlive) {
	Harness h;
	ToastHost toasts;
	consumeFrameRequests();
	h.inFrame([&] { layout(toasts, Rect{0.0f, 0.0f, 400.0f, 300.0f}); });
	EXPECT_EQ(consumeFrameRequests(), 0);         // 没有 Toast：不请求

	toasts.toast("hello", 3.0f);
	h.inFrame([&] { layout(toasts, Rect{0.0f, 0.0f, 400.0f, 300.0f}); });
	EXPECT_GT(consumeFrameRequests(), 0);         // 有 Toast：请求续帧
}

TEST(Wg2Core, MonoProviderCanUnregisterDuringLookup) {
	wg2test::Harness h;
	auto token = std::make_shared<int>(42);
	std::weak_ptr<int> alive = token;
	setMonoFontProvider([&, keep = std::move(token)] {
		clearMonoFontProvider(backend::GetCurrentContext());
		EXPECT_FALSE(alive.expired());
		return FontHandle{};
	});
	monoFont();
	EXPECT_TRUE(alive.expired());
}
