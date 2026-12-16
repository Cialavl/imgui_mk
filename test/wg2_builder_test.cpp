module;
#include <gtest/gtest.h>
module mkui_tests;
import std;
import mkui;

namespace {
namespace ui = Mk::ui;
namespace mk = Mk::wg2;
using namespace ui;

struct State { std::string title; float value; };
struct Actions { int calls{}; };
template<class T> concept HasResource = requires(T& t) { t.resource(); };
template<class T> concept HasGap = requires(T b) { b.spacing(2.f); };
template<class T> concept TwoChildren = requires(T b) { b.child(label("a"_id, ""), label("b"_id, "")); };

auto trainingLayout() {
	return column("training"_id).children(
		fragment(label("title"_id, "训练任务"), label("status"_id, "")),
		progressBar("progress"_id), button("cancel"_id, "取消训练"));
}
using Training = mk::VBox<"training", mk::Label<"title">, mk::Label<"status">,
	mk::ProgressBar<"progress">, mk::Button<"cancel">>;
template<class S> concept ExposesStorage = requires { typename S::Widget; };
template<class S> concept PublicStorage = requires { typename S::Storage; };
template<class S> concept PublicApply = requires(S spec, Training& tree) { std::move(spec).apply(tree); };
template<class T> concept AcceptsTemporary = requires(T& t) { t.rebind(State{}); };
using TrainingSpec = decltype(trainingLayout());
static_assert(!ExposesStorage<TrainingSpec> && !PublicStorage<TrainingSpec> && !PublicApply<TrainingSpec>);
static_assert(!AcceptsTemporary<mk::Label<"status", const State>>);
static_assert(std::derived_from<decltype(part(trainingLayout())), Training>);
static_assert(!HasResource<mk::Label<"title">> && !HasResource<mk::Button<"cancel">>);
static_assert(!HasGap<decltype(overlay("root"_id))> && !TwoChildren<decltype(card("test"_id))>);
static_assert(std::same_as<mk::InputInt<"value", State>, mk::InputScalar<"value", std::int32_t, 1, State>>);
static_assert(std::same_as<mk::VBox<"a">, mk::BasicVBox<"a", void>>);

TEST(Wg2Builder, PlainAggregatesKeepTheirOriginalFirstField) {
	mk::InputText<"text", 32> input{"Name", "Type here"};
	mk::Spacer<"space"> space{8.f};
	mk::VBox<"layout", mk::Spacer<"space">> box{{space}, 3.f, 4.f, 5.f};
	EXPECT_EQ(input.name, "Name");
	EXPECT_EQ(input.placeholder, "Type here");
	EXPECT_EQ(box["space"_id].width, 8.f);
	EXPECT_EQ(box.spacing, 3.f);
	EXPECT_EQ(box.marginY, 5.f);
}

TEST(Wg2Builder, UniqueSiblingIdsAndPositionalApply) {
	static_assert(!uniqueChildren<mk::Label<"dup">, mk::Button<"dup">>());
	using Tick = mk::Spacer<"tick">;
	using Page = mk::PageHost<"pages">;
	auto spec = overlay("root"_id).margin(0).children(widget<Tick>(),
		column("column"_id).spacing(1).spacing(0).children(
			row("row"_id).children(label("a"_id, "A"), label("b"_id, "B")),
			card("card"_id).padding(2).padding(5).child(widget<Page>())), widget<mk::ToastHost>());
	using Expected = mk::Overlay<"root", Tick, mk::VBox<"column",
		mk::HBox<"row", mk::Label<"a">, mk::Label<"b">>, mk::Card<"card", Page>>, mk::ToastHost>;
	static_assert(std::derived_from<decltype(part(std::move(spec))), Expected>);
	auto root = part(std::move(spec));
	auto& box = root["column"_id];
	EXPECT_EQ(root.marginX, 0);
	EXPECT_EQ(box.spacing, 0);
	EXPECT_EQ(box.marginY, -1);
	EXPECT_EQ(box["card"_id].paddingY, 5);
	auto& items = box["row"_id].children;
	EXPECT_EQ(std::get<0>(items).text, "A");
	EXPECT_EQ(std::get<1>(items).text, "B");
}

TEST(Wg2Builder, ResourceRebindingAndIsolation) {
	State first{"first", .25f}, second{"second", .75f};
	Actions left, right;
	auto build = [](State& state, Actions& actions) {
		return part(trainingLayout()
			.bind("status"_id, std::as_const(state.title))
			.bind("progress"_id, state.value)
			.bind("cancel"_id, actions, state));
	};
	auto a = build(first, left);
	auto b = build(second, right);
	auto& cancel = a["cancel"_id];
	static_assert(std::same_as<decltype(a["status"_id].resource()), const std::string*>);
	EXPECT_EQ(cancel.resource<State>(), &first);
	EXPECT_EQ(b["cancel"_id].resource<State>(), &second);
	cancel.onClick([&] { ++cancel.resource<Actions>()->calls; });
	cancel.onClick();
	EXPECT_EQ(left.calls, 1);
	EXPECT_EQ(right.calls, 0);
	EXPECT_EQ(a["status"_id].caption(), "first");
	EXPECT_EQ(a["progress"_id].currentValue(), .25f);
	a["status"_id].rebind(second.title);
	a["progress"_id].rebind(second.value);
	cancel.rebind(right, second);
	cancel.onClick();
	EXPECT_EQ(right.calls, 1);
	EXPECT_EQ(a["status"_id].caption(), "second");
	EXPECT_EQ(a["progress"_id].currentValue(), .75f);
	second.title = "changed";
	a["status"_id].invalidate();
	EXPECT_EQ(a["status"_id].caption(), "changed");
}

TEST(Wg2Builder, NestedDecoratorAndRegularLeafBorrowResources) {
	std::string state = "ready";
	auto tree = part(column("root"_id).children(
		grid("fields"_id, indent("box"_id, labelText("info"_id)), inputText<32>("edit"_id)))
		.bind("info"_id, std::as_const(state)).bind("edit"_id, state));
	auto& fields = tree["fields"_id];
	EXPECT_EQ(fields["box"_id].child.resource(), &state);
	EXPECT_EQ(fields["edit"_id].resource(), &state);
}

TEST(Wg2Builder, NestedResourceAndRepeatedTypes) {
	std::string status = "就绪";
	int left = 1, right = 2;
	auto tree = part(column("root"_id).children(
		card("frame"_id).child(row("header"_id).children(label("status"_id, ""))),
		button("swap"_id, "交换"))
		.bind("status"_id, status).bind("swap"_id, left, right));
	EXPECT_EQ(tree["frame"_id].child["status"_id].caption(), status);
	EXPECT_EQ(tree["swap"_id].resource<0>(), &left);
	EXPECT_EQ(tree["swap"_id].resource<1>(), &right);
}

struct UnitPanel {
	std::string* calls;
	Mk::View<UnitPanel> ui;
	auto layout() { return label("status"_id, ""); }
	void init() { *calls += 'i'; EXPECT_TRUE(ui.valid()); }
	void connect(int& count) { *calls += 'c'; ++count; ui.root().text = "就绪"; }
};
struct PairScreen {
	static constexpr auto title = "panel order";
	std::string calls;
	int counter{};
	Mk::View<PairScreen> window;
	auto layout() {
		return row("row"_id).children(component("pure"_id, UnitPanel{&calls}),
			component("bound"_id, UnitPanel{&calls}).connect(counter));
	}
	void init() { calls += 'w'; EXPECT_TRUE(window["bound"_id].ui.valid()); }
};

TEST(Wg2PostNative, PanelActivationOrderAndAutomaticRetirement) {
	Mk::WindowRef<PairScreen> weak;
	Mk::View<UnitPanel> view;
	{
		Mk::Window<PairScreen> app;
		weak = app.weak();
		view = app["bound"_id].ui;
		app.show();
		app.hide();
		app.show();
		EXPECT_EQ(app->calls, "iicw");
		EXPECT_EQ(app->counter, 1);
		EXPECT_EQ(view.root().caption(), "就绪");
		EXPECT_TRUE(app["pure"_id].ui.root().caption().empty());
	}
	Mk::engine().run();
	EXPECT_FALSE(weak);
	EXPECT_FALSE(view.valid());
}

TEST(Wg2Builder, ControlledValuesOnlyDirtyTheirBranchWhenChanged) {
	auto tree = part(trainingLayout());
	mk::detail::TreeBinding binding;
	auto b = mk::BorrowedWidget::of(tree);
	b.bindFn(&tree, nullptr, binding);
	auto& title = tree["title"_id];
	auto& progress = tree["progress"_id];
	const auto initial = mk::widgetChrome(tree).version;
	title.text = "训练任务";
	EXPECT_EQ(mk::widgetChrome(tree).version, initial);
	title.text = "完成";
	EXPECT_GT(mk::widgetChrome(tree).version, initial);
	auto changed = mk::widgetChrome(tree).version;
	progress.value = .5f;
	EXPECT_EQ(mk::widgetChrome(tree).version, changed);
	EXPECT_EQ(mk::widgetChrome(progress).dirty, Mk::Dirty::Paint);
	EXPECT_EQ(mk::widgetChrome(tree["cancel"_id]).dirty, Mk::Dirty::None);
	title.textColor = mk::ColorSlot::TextDisabled;
	EXPECT_EQ(mk::widgetChrome(tree).version, changed);
	tree.spacing = 17;
	auto adjusted = mk::widgetChrome(tree).version;
	EXPECT_GT(adjusted, changed);
	tree.spacing = 17;
	EXPECT_EQ(mk::widgetChrome(tree).version, adjusted);
	mk::setFixedSize(progress, 100, 20);
	adjusted = mk::widgetChrome(tree).version;
	mk::setFixedSize(progress, 100, 20);
	EXPECT_EQ(mk::widgetChrome(tree).version, adjusted);
	binding.reset();
}

namespace TypedUI {
auto layout() {
	return column("form"_id).children(
		label("value"_id, "0"),
		row("actions"_id).children(button("add"_id, "+")));
}
struct Screen {
	static constexpr auto title = "view";
	int count{};
	Mk::View<Screen> window;
	auto layout() { return TypedUI::layout(); }
	void init() {
		auto& w = window.host();
		window["actions"_id]["add"_id].onClick([this] { onMessage(count + 1); });
		window["actions"_id].enabled = false;
		EXPECT_TRUE(window.valid());
		EXPECT_EQ(window.id(), w.id());
		auto pending = window["value"_id].weak();
		EXPECT_EQ(pending.get(), &window["value"_id]);
	}
	void onMessage(int n) {
		count = n;
		window["value"_id].text = std::to_string(n);
	}
};

using View = Mk::View<Screen>;
static_assert(std::same_as<decltype(std::declval<View&>()["value"_id]), mk::Label<"value">&>);
static_assert(std::same_as<decltype(std::declval<View&>()["actions"_id]["add"_id]), mk::Button<"add">&>);
static_assert(!std::is_move_constructible_v<Mk::Window<Screen>>);
}

TEST(Wg2PostNative, TypedViewTracksOnlyItsOwnContent) {
	auto& en = Mk::engine();
	Mk::Window<TypedUI::Screen> aOwner(Mk::Floating{}.size(300, 160));
	aOwner.setTitle("view");
	auto a = aOwner.weak();
	Mk::Window<TypedUI::Screen> bOwner(Mk::Floating{}.size(300, 160));
	bOwner.setTitle("view");
	auto b = bOwner.weak();
	auto& w = *a.getWindow();
	auto& view = a.get()->window;
	auto old = view;
	auto node = view["value"_id].weak();
	EXPECT_EQ(&view.find("add"_id), &view["actions"_id]["add"_id]);
	EXPECT_FALSE(mk::widgetChrome(view["actions"_id]).enabled);
	view["actions"_id].enabled = true;
	EXPECT_TRUE(mk::widgetChrome(view["actions"_id]).enabled);
	view["actions"_id]["add"_id].onClick();
	EXPECT_EQ(view["value"_id].text.get(), "1");
	EXPECT_EQ(b.get()->window["value"_id].text.get(), "0");
	a.hide();
	a.show();
	EXPECT_TRUE(old.valid());
	EXPECT_EQ(node.get(), &view["value"_id]);
	EXPECT_TRUE(a.endpoint<int>().post(8));
	EXPECT_TRUE(w.post([&] {
		EXPECT_EQ(view["value"_id].text.get(), "8");
		a.close();
		b.close();
	}));
	auto survivor = b.get()->window;
	en.run();
	EXPECT_FALSE(old.valid());
	EXPECT_EQ(node.get(), nullptr);
	EXPECT_THROW((void)old.root(), std::logic_error);
	EXPECT_FALSE(survivor.valid());
	EXPECT_THROW(survivor.show(), std::logic_error);
}

TEST(Wg2PostNative, FactoryComponentsConstructInPlaceAndRetireAfterTraversal) {
	struct Chart {
		int& live;
		explicit Chart(int& count) : live(count) { ++live; }
		Chart(const Chart&) = delete;
		Chart(Chart&&) = delete;
		~Chart() { --live; }
		mk::ChromeSlot chromeSlot;
		mk::Size hint(const mk::Size&) const { return {}; }
		void draw(const mk::Rect&) {}
	};
	int live = 0;
	struct Charts {
		int& live;
		const char* title = "factory";
		auto layout() {
			auto make = [this] { return Chart(live); };
			return column("charts"_id).children(customWidget("left"_id, make),
				card("card"_id).child(customWidget("right"_id, make)));
		}
	};
	Mk::Window<Charts> charts(Mk::Floating{}.size(300, 160), live);
	static_assert(std::same_as<decltype(charts["left"_id]), Chart&>);
	EXPECT_EQ(live, 2);
	EXPECT_EQ(mk::parentOf(charts["left"_id]), &charts.root());
	EXPECT_EQ(mk::parentOf(charts["card"_id]["right"_id]), &charts["card"_id]);
	auto weak = charts["card"_id].weak();
	charts.close();
	Mk::engine().run();
	EXPECT_EQ(weak.get(), nullptr);
	EXPECT_EQ(live, 0);
}

TEST(Wg2PostNative, TypedPageBookAndResourceViews) {
	struct Pages {
		const char* title = "pages";
		auto layout() {
			return pageBook("book"_id).pages(
				page("first"_id, "A", label("title"_id, "hello")),
				pageGroup("group"_id, "tools").pages(page("second"_id, "B", label("title"_id, "world"))));
		}
	};
	Mk::Window<Pages> book;
	EXPECT_EQ(book.root().pageCount(), 2);
	EXPECT_STREQ(book.root().nav().pageTitle(1), "B");
	book.close();
	Mk::engine().run();
	EXPECT_FALSE(book);
}

struct Page : mk::Label<"page", std::string> {
	~Page() { EXPECT_EQ(resource(), nullptr); }
};

struct Screen {
	const char* title = "Screen";
	Mk::View<Screen> window;
	auto layout() { return Mk::ui::widget<mk::VBox<"root", mk::Card<"panel", Page>>>(); }
	static inline std::string order;

	Mk::CloseAction action = Mk::CloseAction::Reject;
	int result{};
	void init() {
		auto& w = window.host();
		EXPECT_EQ(Mk::engine().find<Screen>(w.id()), nullptr);
		w.onCloseRequest([this] { return action; });
		order += 'I';
		window["panel"_id].child.rebind(order);
	}
	~Screen() {
		EXPECT_FALSE(window.valid());
		order += 'C';
	}
	void onMessage(int n) { result += n; }
	Mk::CloseAction onCloseRequest() { return action; }
};

TEST(Wg2PostNative, OwnedScreenLifecycleVetoAndGeneration) {
	auto& engine = Mk::engine();
	Screen::order.clear();
	Mk::Window<Screen> firstOwner(Mk::Floating{}.size(320, 180));
	firstOwner.setTitle("owned");
	auto first = firstOwner.weak();
	auto old = first.endpoint<int>();
	const auto id = first.id();
	ASSERT_TRUE(first);
	EXPECT_EQ(Screen::order, "I");
	auto& root = first.get()->window.root();
	EXPECT_EQ(mk::parentOf(root["panel"_id].child), &root["panel"_id]);
	EXPECT_EQ(engine.find<State>(id), nullptr);
	first.close();
	ASSERT_TRUE(first);
	first.get()->action = Mk::CloseAction::Hide;
	first.close();
	EXPECT_FALSE(first.getWindow()->visible());
	std::jthread producer([old] { EXPECT_TRUE(old.post(3)); });
	producer.join();
	ASSERT_TRUE(first.getWindow()->post([&] {
		EXPECT_EQ(first.get()->result, 3);
		first.get()->action = Mk::CloseAction::Close;
		first.close();
		EXPECT_FALSE(first);
		EXPECT_FALSE(old.post(1));
		EXPECT_EQ(Screen::order, "I");
	}));
	engine.run();
	EXPECT_EQ(Screen::order, "I");
	EXPECT_FALSE(firstOwner->window.valid());
	Mk::Window<Screen> nextOwner(Mk::Floating{}.size(320, 180));
	nextOwner.setTitle("owned");
	auto next = nextOwner.weak();
	EXPECT_EQ(next.id().slot, id.slot);
	EXPECT_NE(next.id().generation, id.generation);
	EXPECT_FALSE(old.post(4));
	EXPECT_EQ(engine.find<Screen>(id), nullptr);
	next.get()->action = Mk::CloseAction::Close;
	next.close();
	engine.run();
}

struct TreeProbe {
	static inline std::string order;
	struct Leaf : mk::Label<"leaf"> {};
	struct Branch : mk::Label<"branch"> {
		Leaf leaf;
		template<class F> void visitChildren(F visit) { visit(leaf); }
	};
	const char* title = "TreeProbe";
	Mk::View<TreeProbe> window;
	auto layout() { return Mk::ui::widget<mk::VBox<"tree", mk::Card<"card", Branch>>>(); }
	Mk::EventBus* bus{};
	void init() {
		bus = &window.events();
		order += 'A';
	}
	~TreeProbe() { order += 'G'; }
};

TEST(Wg2PostNative, TreeTraversalAndWindowBusIsolation) {
	auto& engine = Mk::engine();
	TreeProbe::order.clear();
	Mk::Window<TreeProbe> firstOwner(Mk::Floating{}.size(300, 180));
	firstOwner.setTitle("first");
	auto first = firstOwner.weak();
	EXPECT_EQ(TreeProbe::order, "A");
	auto& branch = first.get()->window.root()["card"_id].child;
	EXPECT_EQ(mk::parentOf(branch.leaf), &branch);
	Mk::Window<TreeProbe> secondOwner(Mk::Floating{}.size(300, 180));
	secondOwner.setTitle("second");
	auto second = secondOwner.weak();
	EXPECT_NE(first.get()->bus, second.get()->bus);
	int calls = 0;
	auto sub = first.get()->bus->on<int>([&](int) { ++calls; });
	second.get()->bus->emit(1);
	EXPECT_EQ(calls, 0);
	first.get()->bus->emit(1);
	EXPECT_EQ(calls, 1);
	engine.quit();
	engine.run();
	EXPECT_EQ(TreeProbe::order, "AA");
	EXPECT_FALSE(firstOwner->window.valid());
	EXPECT_FALSE(sub.valid());
	sub.reset();
}

struct AutoPages {
	struct First {
		static constexpr auto title = "first";
		mk::Label<"text", const std::string> root;
	};
	struct Second {
		static constexpr auto title = "second";
		mk::Label<"other"> root;
	};
	using Pages = std::tuple<First, mk::PageGroup<"group", mk::PageGroup<"subgroup", Second>>>;
	std::string data = "borrowed";
	struct Book : mk::PageBook<"book", mk::EmptyFooter, void, Pages> {
		~Book() {
			EXPECT_EQ(pageCount(), 0);
			EXPECT_EQ(nav().pageCount(), 0);
			EXPECT_EQ(std::get<0>(pages).root.resource(), nullptr);
		}
	};
	const char* title = "AutoPages";
	Mk::View<AutoPages> window;
	auto layout() { return widget<Book>(); }
	static inline int destroyed{};
	void init() {
		auto& root = window.root();
		std::get<0>(root.pages).root.rebind(data);
		root.current = 1;
	}

	// 页面和窗口都由框架解绑，业务对象随后随作用域析构。
	~AutoPages() {
		EXPECT_FALSE(window.valid());
		EXPECT_EQ(data, "borrowed");
		++destroyed;
	}
};

TEST(Wg2PostNative, AutomaticPageAssemblyAndCleanupWithoutHooks) {
	auto& engine = Mk::engine();
	AutoPages::destroyed = 0;
	{
		Mk::Window<AutoPages> handleOwner(Mk::Floating{}.size(360, 220));
		handleOwner.setTitle("automatic pages");
		auto handle = handleOwner.weak();
		auto& book = handle.get()->window.root();
		EXPECT_EQ(book.pageCount(), 2);
		EXPECT_EQ(book.nav().pageCount(), 2);
		EXPECT_STREQ(book.nav().pageTitle(0), "first");
		EXPECT_STREQ(book.currentTitle(), "second");
		EXPECT_EQ(std::get<0>(book.pages).root.resource(), &handle.get()->data);
		handle.hide();
		handle.show();
		EXPECT_EQ(book.pageCount(), 2);
		handle.close();
		engine.run();
		EXPECT_FALSE(handleOwner->window.valid());
		EXPECT_EQ(AutoPages::destroyed, 0);
	}
	EXPECT_EQ(AutoPages::destroyed, 1);
}

// 故意把同一节点公开两次，令提交挂载在遍历中途失败。
template<class Child>
struct InvalidBranch : mk::VBox<"invalid", Child> {
	~InvalidBranch() {
		EXPECT_FALSE(mk::nodeOf(*this));
		if constexpr (requires (Child& c) { c.resource(); })
			EXPECT_EQ(std::get<0>(this->children).resource(), nullptr);
	}
	template<class F> void visitChildren(F fn) {
		fn(std::get<0>(this->children));
		fn(std::get<0>(this->children));
	}
};
struct FailedMount {
	const char* title = "FailedMount";
	Mk::View<FailedMount> window;
	auto layout() { return Mk::ui::widget<InvalidBranch<mk::Label<"first", std::string>>>(); }
	static inline std::string calls;
	~FailedMount() {
		EXPECT_FALSE(window.valid());
		calls += 'C';
	}
};

TEST(Wg2PostNative, FailedMountCleansOnlyInitializedNodes) {
	FailedMount::calls.clear();
	auto& engine = Mk::engine();
	ASSERT_THROW((void)Mk::Window<FailedMount>{}, std::runtime_error);
	engine.run();
	EXPECT_EQ(FailedMount::calls, "C");
}

TEST(Wg2PostNative, TexturesRejectForeignAndRetiredHandles) {
	Mk::Window<Screen> aOwner(Mk::Floating{}.size(300, 200));
	aOwner.setTitle("texture-owner");
	auto a = aOwner.weak();
	Mk::Window<Screen> bOwner(Mk::Floating{}.size(300, 200));
	bOwner.setTitle("texture-peer");
	auto b = bOwner.weak();
	a.get()->action = b.get()->action = Mk::CloseAction::Close;
	auto& first = *a.getWindow();
	auto& second = *b.getWindow();
	mk::TextureHandle image{};
	ASSERT_TRUE(first.post([&] {
		const std::array<std::uint8_t, 4> pixel{255, 100, 10, 255};
		image = mk::loadTextureRGBA(pixel, 1, 1);
		EXPECT_TRUE(image);
		mk::setDefaultTexture(image);
		EXPECT_EQ(mk::textureOr({}), image);
		EXPECT_TRUE(second.post([&] {
			EXPECT_NE(mk::textureOr(image), image);
			EXPECT_TRUE(first.post([&] {
				EXPECT_EQ(mk::textureOr(image), image);
				mk::deleteTexture(image);
				EXPECT_NE(mk::textureOr(image), image);
				EXPECT_NE(mk::defaultTexture(), image);
				first.close();
				second.close();
			}));
		}));
	}));
	Mk::engine().run();
}

struct DockedScreen {
	const char* title = "DockedScreen";
	Mk::View<DockedScreen> window;
	auto layout() { return Mk::ui::column(Mk::wg2::IdTag<"root">{}).children(
		Mk::ui::label(Mk::wg2::IdTag<"title">{}, "panel"),
		Mk::ui::widget<mk::ProgressBar<"progress">>()); }

	int received{};
	mk::TextureHandle image;
	void init() {
		auto& w = window.host();
		const std::array<std::uint8_t, 4> pixel{255, 100, 10, 255};
		image = mk::loadTextureRGBA(pixel, 1, 1);
		w.onFrame([this] { EXPECT_EQ(mk::textureOr(image), image); });
	}
	void onMessage(int value) { received += value; }
};

TEST(Wg2PostNative, EmbeddedFloatDockPreservesIdentityAndDelivery) {
	auto& en = Mk::engine();
	Mk::Window<DockedScreen> mainOwner(Mk::Floating{}.size(520, 400));
	mainOwner.setTitle("dock host");
	auto main = mainOwner.weak();
	Mk::Window<DockedScreen> panelOwner(mainOwner, Mk::Embedded::left(160));
	panelOwner.setTitle("panel");
	auto panel = panelOwner.weak();
	auto* original = panel.get();
	auto* parent = main.getWindow();
	auto id = panel.id();
	Mk::Sender<int> send = panel.endpoint<int>();
	EXPECT_FALSE(parent->visible());
	EXPECT_EQ(original->window.host().rootId(), main.id());
	EXPECT_EQ(original->window.host().parentId(), main.id());
	EXPECT_EQ(parent->childrenIds(), (std::vector<Mk::WindowId>{id}));
	EXPECT_EQ(mk::nodeOf(original->window["title"_id]).window(), &original->window.host());
	EXPECT_EQ(mk::nodeOf(original->window["title"_id]).rootWindow(), parent);
	EXPECT_EQ(original->window.host().nativeWindowHandle(), parent->nativeWindowHandle());
	main.show();
	panel.show();
	int frames{};
	parent->setContinuousRendering(true);
	const double deadline = Mk::wg2::backend::Now() + 3;
	parent->onFrame([&] {
		if (frames == 3 && original->window.host().embedded() && Mk::wg2::backend::Now() < deadline) return;
		++frames;
		EXPECT_EQ(panel.get(), original);
		EXPECT_EQ(panel.id(), id);
		if (frames == 2) {
			EXPECT_FLOAT_EQ(original->window.host().contentRect().w, 160);
			panel.floatOut(Mk::Floating().size(300, 180).center());
			EXPECT_TRUE(send.post(1));
		} else if (frames == 4) {
			EXPECT_NE(original->window.host().nativeWindowHandle(), parent->nativeWindowHandle());
			panel.dock(Mk::Embedded::right(130));
			EXPECT_TRUE(send.post(2));
		} else if (frames == 7) {
			EXPECT_EQ(original->window.host().nativeWindowHandle(), parent->nativeWindowHandle());
			EXPECT_FLOAT_EQ(original->window.host().contentRect().w, 130);
			EXPECT_EQ(original->received, 3);
			main.close();
		}
	});
	en.run();
	EXPECT_EQ(frames, 7);
	EXPECT_FALSE(panel);
	EXPECT_FALSE(send.post(4));
}

TEST(Wg2PostNative, WorkspaceRestoresByKeyAndRejectsPartialChanges) {
	auto& en = Mk::engine();
	Mk::Window<DockedScreen> mainOwner(Mk::Floating{}.size(500, 360));
	mainOwner.setTitle("localized host");
	auto main = mainOwner.weak();
	Mk::Window<DockedScreen> aOwner(mainOwner, Mk::Embedded::fill());
	aOwner.setTitle("same title");
	auto a = aOwner.weak();
	Mk::Window<DockedScreen> bOwner(mainOwner, Mk::Embedded::fill());
	bOwner.setTitle("same title");
	auto b = bOwner.weak();
	Mk::Window<DockedScreen> edgeOwner(mainOwner, Mk::Embedded::left(140).limits(90, 210));
	edgeOwner.setTitle("tools");
	auto edge = edgeOwner.weak();
	edge.getWindow()->setLayoutKey("tools");
	edge.show();
	auto* w = main.getWindow();
	w->setLayoutKey("editor");
	a.getWindow()->setLayoutKey("a");
	b.getWindow()->setLayoutKey("b");
	main.show();
	a.show();
	b.show();
	const auto saved = w->saveWorkspace();
	EXPECT_EQ(saved.find("same title"), std::string::npos);
	auto invalidLimits = saved;
	auto sizes = invalidLimits.find(" 140 90 210 ");
	ASSERT_NE(sizes, std::string::npos);
	invalidLimits.replace(sizes, 12, " 140 190 210 ");
	EXPECT_FALSE(w->restoreWorkspace(invalidLimits));
	EXPECT_EQ(w->saveWorkspace(), saved);
	a.getWindow()->setTitle("new title");
	a.hide();
	auto changed = w->saveWorkspace();
	EXPECT_NE(changed, saved);
	EXPECT_FALSE(w->restoreWorkspace(saved.substr(0, saved.size()/2)));
	EXPECT_FALSE(w->restoreWorkspace(saved + "garbage"));
	EXPECT_EQ(w->saveWorkspace(), changed);
	b.getWindow()->setLayoutKey("a");
	EXPECT_FALSE(w->restoreWorkspace(saved));
	b.getWindow()->setLayoutKey("b");
	EXPECT_TRUE(w->restoreWorkspace(saved));
	EXPECT_EQ(w->saveWorkspace(), saved);
	auto original = b.id();
	w->setContinuousRendering(true);
	int frames{};
	const double deadline = Mk::wg2::backend::Now() + 3;
	w->onFrame([&] {
		if (frames == 3 && b.getWindow()->embedded() && Mk::wg2::backend::Now() < deadline) return;
		++frames;
		if (frames == 2) b.floatOut(Mk::Floating().size(320, 200));
		if (frames == 4) {
			EXPECT_FALSE(b.getWindow()->embedded());
			EXPECT_TRUE(w->restoreWorkspace(saved));
		}
		if (frames == 7) {
			EXPECT_EQ(b.id(), original);
			EXPECT_TRUE(b.getWindow()->embedded());
			EXPECT_TRUE(b.getWindow()->visible());
			main.close();
		}
	});
	en.run();
	EXPECT_EQ(frames, 7);
}

TEST(Wg2PostNative, FailedInitNeverPublishesOrDereferencesMembers) {
	struct Broken {
		const char* title = "Broken";
		Mk::View<Broken> window;
		auto layout() { return Mk::ui::widget<mk::Label<"pending">>(); }
		void init() {
			auto& w = window.host();
			EXPECT_EQ(Mk::engine().getWindow(w.id()), nullptr);
			throw std::runtime_error("init");
		}
	};
	auto& en = Mk::engine();
	Mk::Window<DockedScreen> peerOwner;
	peerOwner.setTitle("peer");
	auto peer = peerOwner.weak();
	ASSERT_THROW((void)Mk::Window<Broken>{}, std::runtime_error);
	EXPECT_TRUE(peer);
	peer.close();
	en.run();
}

struct FailingFrameChild {
	const char* title = "FailingFrameChild";
	Mk::View<FailingFrameChild> window;
	auto layout() { return label("nested"_id, ""); }
	static inline Mk::WindowId failed{};
	static inline int destroyed{}, closing{};
	void init() {
		failed = window.id();
		window.onClosing([] { ++closing; });
		throw std::runtime_error("frame child init");
	}
	~FailingFrameChild() {
		EXPECT_FALSE(window.valid());
		++destroyed;
	}
};

TEST(Wg2PostNative, FrameMountFailureRetiresWithoutPublishingOrReusingSlot) {
	auto& en = Mk::engine();
	FailingFrameChild::destroyed = FailingFrameChild::closing = 0;
	Mk::Window<DockedScreen> peerOwner(Mk::Floating{}.size(360, 240));
	peerOwner.setTitle("peer");
	auto peer = peerOwner.weak();
	std::optional<Mk::Window<DockedScreen>> survivorOwner;
	Mk::WindowRef<DockedScreen> survivor;
	auto& w = *peer.getWindow();
	w.setContinuousRendering(true);
	int frames{};
	w.onFrame([&] {
		if (++frames == 2) {
			const auto context = mk::backend::GetCurrentContext();
			EXPECT_THROW((void)Mk::Window<FailingFrameChild>(peerOwner, Mk::Floating().size(320, 200)),
				std::runtime_error);
			EXPECT_EQ(mk::backend::GetCurrentContext(), context);
			EXPECT_TRUE(w.childrenIds().empty());
			EXPECT_EQ(FailingFrameChild::destroyed, 1);
			survivor = survivorOwner.emplace(peerOwner, Mk::Embedded::fill()).weak();
			ASSERT_TRUE(survivor);
			EXPECT_NE(survivor.id().slot, FailingFrameChild::failed.slot);
			EXPECT_FALSE(en.getWindow(FailingFrameChild::failed));
			EXPECT_EQ(FailingFrameChild::closing, 0);
			survivor.show();
		}
		if (frames == 6) {
			EXPECT_TRUE(survivor);
			peer.close();
		}
	});
	peer.show();
	en.run();
	EXPECT_EQ(frames, 6);
	EXPECT_EQ(FailingFrameChild::destroyed, 1);
}

TEST(Wg2PostNative, QuitCollectsRootDecisionsBeforeClosingAnything) {
	auto& en = Mk::engine();
	Mk::Window<DockedScreen> aOwner;
	aOwner.setTitle("a");
	auto a = aOwner.weak();
	Mk::Window<DockedScreen> bOwner;
	bOwner.setTitle("b");
	auto b = bOwner.weak();
	b.getWindow()->onCloseRequest([] { return Mk::CloseAction::Reject; });
	en.quit();
	EXPECT_TRUE(a && b);
	b.getWindow()->onCloseRequest({});
	en.quit();
	EXPECT_FALSE(a || b);
	en.run();
}

struct Lifecycle {
	const char* title = "Lifecycle";
	Mk::View<Lifecycle> window;
	auto layout() { return Mk::ui::widget<mk::Label<"label">>(); }
	static inline std::string calls;
	char tag{};
	void init() {
		auto& w = window.host();
		w.onClosing([this] { calls += tag; });
		w.onShow([this] { onShow(); });
		w.onHide([this] { onHide(); });
		w.onResize([this](int width, int height) { onResize(width, height); });
	}
	void onShow() { calls += '+'; }
	void onHide() { calls += '-'; }
	void onResize(int w, int h) { if (w > 0 && h > 0) calls += 's'; }

};

TEST(Wg2PostNative, OwnedChildrenReleaseBeforeParentAndPeerSurvives) {
	auto& engine = Mk::engine();
	Lifecycle::calls.clear();
	Mk::Window<Lifecycle> hostOwner(Mk::Floating{}.size(300, 200));
	hostOwner.setTitle("host");
	auto host = hostOwner.weak();
	Mk::Window<Lifecycle> childOwner(hostOwner, Mk::Floating().size(300, 200));
	childOwner.setTitle("child");
	auto child = childOwner.weak();
	Mk::Window<Lifecycle> peerOwner(Mk::Floating{}.size(300, 200));
	peerOwner.setTitle("peer");
	auto peer = peerOwner.weak();
	host.show(); child.show(); peer.show();
	host.get()->tag = 'A';
	child.get()->tag = 'B';
	peer.get()->tag = 'C';
	ASSERT_TRUE(host.getWindow()->post([=] {
		child.hide();
		EXPECT_TRUE(host.getWindow()->post([=] {
			EXPECT_NE(Lifecycle::calls.find('-'), std::string::npos);
			host.close();
			EXPECT_FALSE(host);
			EXPECT_FALSE(child);
			EXPECT_TRUE(peer);
			peer.close();
		}));
	}));
	engine.run();
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, '+'), 3);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 's'), 3);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 'C'), 1);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 'A'), 1);
	EXPECT_LT(Lifecycle::calls.find('B'), Lifecycle::calls.find('A'));
	EXPECT_THROW((void)Mk::Window<Lifecycle>(hostOwner, Mk::Embedded::fill()), std::invalid_argument);
}
} // namespace
