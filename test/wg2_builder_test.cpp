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
	return column<State>("training"_id).children(
		label("title"_id, "训练任务"), label<const State>("status"_id, ""),
		widget<mk::ProgressBar<"progress", const State>>(), button<Actions>("cancel"_id, "取消训练"));
}
using Training = mk::BasicVBox<"training", State, mk::Label<"title">, mk::Label<"status", const State>,
	mk::ProgressBar<"progress", const State>, mk::Button<"cancel", std::function<void()>, Actions>>;
template<class S> concept ExposesStorage = requires { typename S::Widget; };
template<class S> concept PublicStorage = requires { typename S::Storage; };
template<class S> concept PublicApply = requires(S spec, Training& tree) { std::move(spec).apply(tree); };
template<class T> concept AcceptsTemporary = requires(T& t) { t.rebind(State{}); };
using TrainingSpec = decltype(trainingLayout());
static_assert(!ExposesStorage<TrainingSpec> && !PublicStorage<TrainingSpec> && !PublicApply<TrainingSpec>);
static_assert(!AcceptsTemporary<mk::Label<"status", const State>>);
static_assert(std::same_as<decltype(std::declval<TrainingSpec::View&>().root()), Training&>);
static_assert(std::same_as<decltype(std::declval<Training&>()["status"_id].resource()), const State*>);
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
	static_assert(std::same_as<decltype(std::declval<decltype(spec)::View&>().root()), Expected&>);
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
	auto a = part(trainingLayout());
	auto b = part(trainingLayout());
	auto bind = [](Training& box, State& state, Actions& actions) {
		mk::setResource(box, &state);
		mk::setResource(box["status"_id], &state);
		mk::setResource(box["progress"_id], &state);
		mk::setResource(box["cancel"_id], &actions);
	};
	for (auto* box : {&a, &b}) {
		auto& title = (*box)["status"_id];
		auto& progress = (*box)["progress"_id];
		auto& cancel = (*box)["cancel"_id];
		title.textFn = [&title] { return title.resource() ? title.resource()->title : std::string{}; };
		progress.fractionFn = [&progress] { return progress.resource() ? progress.resource()->value : 0.f; };
		cancel.onClick([&cancel] { if (cancel.resource()) ++cancel.resource()->calls; });
		EXPECT_EQ(title.textFn(), "");
		EXPECT_EQ(progress.fractionFn(), 0);
		cancel.onClick();
	}
	bind(a, first, left);
	bind(b, second, right);
	a["cancel"_id].onClick();
	EXPECT_EQ(left.calls, 1);
	EXPECT_EQ(right.calls, 0);
	EXPECT_EQ(a["status"_id].textFn(), "first");
	a.rebind(second);
	EXPECT_EQ(a["progress"_id].fractionFn(), .25f);
	bind(a, second, right);
	EXPECT_EQ(a["status"_id].textFn(), "second");
	EXPECT_EQ(a["progress"_id].fractionFn(), .75f);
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
using View = decltype(layout())::View;
static_assert(std::same_as<decltype(std::declval<View&>()["value"_id]), mk::Label<"value">&>);
static_assert(std::same_as<decltype(std::declval<View&>()["actions"_id]["add"_id]), mk::Button<"add">&>);

struct Screen {
	int count{};
	View window;
	explicit Screen(Mk::window& w) : window(w.mountLayout(layout())) {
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

static_assert(std::same_as<decltype(Mk::engine().create<Screen>("probe")), Mk::WindowHandle<Screen>>);
static_assert(requires(Mk::window& w, std::function<void()> callback) {
	w.onFrame(callback);
	{ w.mountLayout(layout()) } -> std::same_as<View>;
});
}

TEST(Wg2PostNative, TypedViewTracksOnlyItsOwnContent) {
	auto& en = Mk::engine();
	auto a = en.create<TypedUI::Screen>("view", 300, 160);
	auto b = en.create<TypedUI::Screen>("view", 300, 160);
	auto& w = *a.getWindow();
	auto& view = a.get()->window;
	auto old = view;
	auto node = view["value"_id].weak();
	auto slot = view.slot();
	EXPECT_FALSE(mk::widgetChrome(view["actions"_id]).enabled);
	view["actions"_id].enabled = true;
	EXPECT_TRUE(mk::widgetChrome(view["actions"_id]).enabled);
	view["actions"_id]["add"_id].onClick();
	EXPECT_EQ(view["value"_id].text.get(), "1");
	EXPECT_EQ(b.get()->window["value"_id].text.get(), "0");
	EXPECT_THROW(w.mountLayout(TypedUI::layout()), std::invalid_argument);
	EXPECT_THROW(b.get()->window.replaceLayout(slot, TypedUI::layout()), std::invalid_argument);
	EXPECT_TRUE(old.valid());
	view = view.replaceLayout(slot, TypedUI::layout());
	EXPECT_EQ(view.slot(), slot);
	EXPECT_FALSE(old.valid());
	EXPECT_THROW((void)old.root(), std::logic_error);
	EXPECT_EQ(node.get(), nullptr);
	EXPECT_EQ(view["value"_id].text.get(), "0");
	EXPECT_TRUE(a.endpoint<int>().post(8));
	EXPECT_TRUE(w.post([&] {
		EXPECT_EQ(view["value"_id].text.get(), "8");
		EXPECT_TRUE(w.removeLayout(slot));
		EXPECT_FALSE(view.valid());
		auto fresh = w.mountLayout(TypedUI::layout());
		EXPECT_NE(fresh.slot(), slot);
		EXPECT_FALSE(w.removeLayout(slot));
		a.requestClose();
		b.requestClose();
	}));
	auto survivor = b.get()->window;
	en.run();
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
	auto factory = [&] { return Chart(live); };
	auto& en = Mk::engine();
	auto handle = en.create<TypedUI::Screen>("factory", 300, 160);
	auto& w = *handle.getWindow();
	auto spec = column("charts"_id).children(component("left"_id, factory),
		card("card"_id).child(component("right"_id, factory)));
	EXPECT_EQ(live, 0);
	auto view = w.mountLayout(std::move(spec));
	static_assert(std::same_as<decltype(view["left"_id]), Chart&>);
	EXPECT_EQ(live, 2);
	EXPECT_EQ(mk::parentOf(view["left"_id]), &view.root());
	EXPECT_EQ(mk::parentOf(view["card"_id]["right"_id]), &view["card"_id]);
	auto single = w.mountLayout(component("single"_id, factory));
	static_assert(std::same_as<decltype(single.root()), Chart&>);
	EXPECT_EQ(live, 3);
	auto* root = &view.root();
	auto weak = view["card"_id].weak();
	w.node().visitChildren([&](Mk::NodeView node) {
		if (node.address() != root) return;
		EXPECT_TRUE(w.removeLayout(view.slot()));
		EXPECT_FALSE(view.valid());
		EXPECT_EQ(weak.get(), nullptr);
		EXPECT_EQ(live, 3);
	});
	EXPECT_EQ(live, 1);
	EXPECT_TRUE(w.removeLayout(single.slot()));
	EXPECT_EQ(live, 0);
	handle.requestClose();
	en.run();
}

TEST(Wg2PostNative, TypedPageBookAndResourceViews) {
	auto& en = Mk::engine();
	State state{"ready", 0.5f};
	auto handle = en.create<TypedUI::Screen>("page view", 300, 160);
	auto& w = *handle.getWindow();
	auto view = w.mountLayout(column("data"_id).borrow(state).children(
		progressBar("p"_id).borrow(std::as_const(state))));
	EXPECT_EQ(view.root().resource(), &state);
	EXPECT_EQ(view["p"_id].resource(), &state);
	auto book = w.mountLayout(pageBook("book"_id).pages(
		page("first"_id, "A", label("title"_id, "hello")),
		pageGroup("group"_id, "tools").pages(page("second"_id, "B", label("title"_id, "world")))));
	EXPECT_EQ(book.root().pageCount(), 2);
	EXPECT_STREQ(book.root().nav().pageTitle(1), "B");
	handle.requestClose();
	en.run();
	EXPECT_FALSE(book.valid());
}

struct Page : mk::Label<"page", std::string> {
	~Page() { EXPECT_EQ(resource(), nullptr); }
	void init() { *resource() += 'i'; }

	void ready() { *resource() += 'r'; }
	void cleanup() { *resource() += 'c'; }
};
struct Screen {
	static inline std::string order;
	decltype(Mk::ui::widget<mk::VBox<"root", mk::Card<"panel", Page>>>())::View rootView;
	mk::VBox<"root", mk::Card<"panel", Page>>& root;
	Mk::CloseAction action = Mk::CloseAction::Reject;
	int result{};
	explicit Screen(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<mk::VBox<"root", mk::Card<"panel", Page>>>())), root(rootView.root()) {
		EXPECT_EQ(Mk::engine().find<Screen>(w.id()), nullptr);
		w.onCloseRequest([this] { return action; });
		order += 'I';
		root["panel"_id].child.rebind(order);
	}
	void ready() { order += 'R'; }
	~Screen() {
		EXPECT_FALSE(rootView.valid());
		order += 'C';
	}
	void onMessage(int n) { result += n; }
	Mk::CloseAction onCloseRequest() { return action; }
};

TEST(Wg2PostNative, OwnedScreenLifecycleVetoAndGeneration) {
	auto& engine = Mk::engine();
	Screen::order.clear();
	auto first = engine.create<Screen>("owned", 320, 180);
	auto old = first.endpoint<int>();
	const auto id = first.id();
	ASSERT_TRUE(first);
	EXPECT_EQ(Screen::order, "I");
	auto& root = first.get()->root;
	EXPECT_EQ(mk::parentOf(root["panel"_id].child), &root["panel"_id]);
	EXPECT_EQ(engine.find<State>(id), nullptr);
	first.requestClose();
	ASSERT_TRUE(first);
	first.get()->action = Mk::CloseAction::Hide;
	first.requestClose();
	EXPECT_FALSE(first.getWindow()->visible());
	std::jthread producer([old] { EXPECT_TRUE(old.post(3)); });
	producer.join();
	ASSERT_TRUE(first.getWindow()->post([&] {
		EXPECT_EQ(first.get()->result, 3);
		first.get()->action = Mk::CloseAction::Close;
		first.requestClose();
		EXPECT_FALSE(first);
		EXPECT_FALSE(old.post(1));
		EXPECT_EQ(Screen::order, "I");
	}));
	engine.run();
	EXPECT_EQ(Screen::order, "IC");
	auto next = engine.create<Screen>("owned", 320, 180);
	EXPECT_EQ(next.id().slot, id.slot);
	EXPECT_NE(next.id().generation, id.generation);
	EXPECT_FALSE(old.post(4));
	EXPECT_EQ(engine.find<Screen>(id), nullptr);
	next.get()->action = Mk::CloseAction::Close;
	next.requestClose();
	engine.run();
}

struct TreeProbe {
	static inline std::string order;
	struct Leaf : mk::Label<"leaf"> {
		void init() { order += '!'; }
		void ready() { order += 'r'; }
		void cleanup() { order += 'c'; }
	};
	struct Branch : mk::Label<"branch"> {
		Leaf leaf;
		template<class F> void visitChildren(F visit) { visit(leaf); }
		void init() { order += 'B'; }
		void ready() { order += 'D'; }
		void cleanup() { order += 'F'; }
	};
	decltype(Mk::ui::widget<mk::VBox<"tree", mk::Card<"card", Branch>>>())::View rootView;
	mk::VBox<"tree", mk::Card<"card", Branch>>& root;
	Mk::EventBus* bus{};
	explicit TreeProbe(Mk::window& w) : bus(&w.events()), rootView(w.mountLayout(Mk::ui::widget<mk::VBox<"tree", mk::Card<"card", Branch>>>())), root(rootView.root()) {
		order += 'A';
	}
	~TreeProbe() { order += 'G'; }
};

TEST(Wg2PostNative, TreeTraversalAndWindowBusIsolation) {
	auto& engine = Mk::engine();
	TreeProbe::order.clear();
	auto first = engine.create<TreeProbe>("first", 300, 180);
	EXPECT_EQ(TreeProbe::order, "A");
	auto& branch = first.get()->root["card"_id].child;
	EXPECT_EQ(mk::parentOf(branch.leaf), &branch);
	auto second = engine.create<TreeProbe>("second", 300, 180);
	EXPECT_NE(first.get()->bus, second.get()->bus);
	int calls = 0;
	auto sub = first.get()->bus->on<int>([&](int) { ++calls; });
	second.get()->bus->emit(1);
	EXPECT_EQ(calls, 0);
	first.get()->bus->emit(1);
	EXPECT_EQ(calls, 1);
	engine.quit();
	engine.run();
	EXPECT_EQ(TreeProbe::order, "AAGG");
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
	decltype(widget<Book>())::View rootView;
	static inline int destroyed{};

	explicit AutoPages(Mk::window& w) : rootView(w.mountLayout(widget<Book>())) {
		auto& root = rootView.root();
		std::get<0>(root.pages).root.rebind(data);
		root.current = 99;
	}

	// 页面和屏幕都不实现 ready 或 cleanup，直接观察引擎完成卸载后的状态。
	~AutoPages() {
		EXPECT_FALSE(rootView.valid());
		EXPECT_EQ(data, "borrowed");
		++destroyed;
	}
};

TEST(Wg2PostNative, AutomaticPageAssemblyAndCleanupWithoutHooks) {
	auto& engine = Mk::engine();
	AutoPages::destroyed = 0;
	auto handle = engine.create<AutoPages>("automatic pages", 360, 220);
	auto& book = handle.get()->rootView.root();
	EXPECT_EQ(book.pageCount(), 2);
	EXPECT_EQ(book.nav().pageCount(), 2);
	EXPECT_STREQ(book.nav().pageTitle(0), "first");
	EXPECT_STREQ(book.currentTitle(), "second");
	EXPECT_EQ(std::get<0>(book.pages).root.resource(), &handle.get()->data);
	handle.hide();
	handle.show();
	EXPECT_EQ(book.pageCount(), 2);
	handle.requestClose();
	engine.run();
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
	static inline std::string calls;
	decltype(Mk::ui::widget<InvalidBranch<mk::Label<"first", std::string>>>())::View rootView;
	InvalidBranch<mk::Label<"first", std::string>>& root;
	explicit FailedMount(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<InvalidBranch<mk::Label<"first", std::string>>>())), root(rootView.root()) {
		calls += 'I';
		root["first"_id].rebind(calls);
	}
	~FailedMount() {
		EXPECT_FALSE(rootView.valid());
		calls += 'C';
	}
};

TEST(Wg2PostNative, FailedMountCleansOnlyInitializedNodes) {
	FailedMount::calls.clear();
	auto& engine = Mk::engine();
	ASSERT_THROW((void)engine.create<FailedMount>("failed mount", 300, 200), std::runtime_error);
	engine.run();
	EXPECT_EQ(FailedMount::calls, "IC");
}

TEST(Wg2PostNative, TexturesRejectForeignAndRetiredHandles) {
	auto a = Mk::engine().create<Screen>("texture-owner", 300, 200);
	auto b = Mk::engine().create<Screen>("texture-peer", 300, 200);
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
				first.requestClose();
				second.requestClose();
			}));
		}));
	}));
	Mk::engine().run();
}

struct DockedScreen {
	Mk::window& win;
	decltype(Mk::ui::label(Mk::wg2::IdTag<"title">{}, "panel"))::View titleView;
	mk::Label<"title">& title;
	decltype(Mk::ui::widget<mk::ProgressBar<"progress">>())::View progressView;
	mk::ProgressBar<"progress">& progress;
	int received{};
	mk::TextureHandle image;
	explicit DockedScreen(Mk::window& w) : win(w), titleView(w.mountLayout(Mk::ui::label(Mk::wg2::IdTag<"title">{}, "panel"))), title(titleView.root()), progressView(w.mountLayout(Mk::ui::widget<mk::ProgressBar<"progress">>())), progress(progressView.root()) {
		const std::array<std::uint8_t, 4> pixel{255, 100, 10, 255};
		image = mk::loadTextureRGBA(pixel, 1, 1);
		w.onFrame([this] { EXPECT_EQ(mk::textureOr(image), image); });
	}
	void onMessage(int value) { received += value; }
};

TEST(Wg2PostNative, EmbeddedFloatDockPreservesIdentityAndDelivery) {
	auto& en = Mk::engine();
	auto main = en.create<DockedScreen>("dock host", 520, 400);
	auto panel = main.createChild<DockedScreen>("panel", Mk::Embedded::left(160));
	auto* original = panel.get();
	auto* parent = main.getWindow();
	auto id = panel.id();
	Mk::Sender<int> send = panel.endpoint<int>();
	EXPECT_FALSE(parent->visible());
	EXPECT_EQ(original->win.rootId(), main.id());
	EXPECT_EQ(original->win.parentId(), main.id());
	EXPECT_EQ(parent->childrenIds(), (std::vector<Mk::WindowId>{id}));
	EXPECT_EQ(mk::nodeOf(original->title).window(), &original->win);
	EXPECT_EQ(mk::nodeOf(original->title).rootWindow(), parent);
	EXPECT_EQ(original->win.nativeWindowHandle(), parent->nativeWindowHandle());
	main.show();
	panel.show();
	int frames{};
	parent->setContinuousRendering(true);
	const double deadline = Mk::wg2::backend::Now() + 3;
	parent->onFrame([&] {
		if (frames == 3 && original->win.embedded() && Mk::wg2::backend::Now() < deadline) return;
		++frames;
		EXPECT_EQ(panel.get(), original);
		EXPECT_EQ(panel.id(), id);
		if (frames == 2) {
			EXPECT_FLOAT_EQ(original->win.contentRect().w, 160);
			panel.floatOut(Mk::Floating().size(300, 180).center());
			EXPECT_TRUE(send.post(1));
		} else if (frames == 4) {
			EXPECT_NE(original->win.nativeWindowHandle(), parent->nativeWindowHandle());
			panel.dock(Mk::Embedded::right(130));
			EXPECT_TRUE(send.post(2));
		} else if (frames == 7) {
			EXPECT_EQ(original->win.nativeWindowHandle(), parent->nativeWindowHandle());
			EXPECT_FLOAT_EQ(original->win.contentRect().w, 130);
			EXPECT_EQ(original->received, 3);
			main.requestClose();
		}
	});
	en.run();
	EXPECT_EQ(frames, 7);
	EXPECT_FALSE(panel);
	EXPECT_FALSE(send.post(4));
}

TEST(Wg2PostNative, WorkspaceRestoresByKeyAndRejectsPartialChanges) {
	auto& en = Mk::engine();
	auto main = en.create<DockedScreen>("localized host", 500, 360);
	auto a = main.createChild<DockedScreen>("same title", Mk::Embedded::fill());
	auto b = main.createChild<DockedScreen>("same title", Mk::Embedded::fill());
	auto edge = main.createChild<DockedScreen>("tools", Mk::Embedded::left(140).limits(90, 210));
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
			main.requestClose();
		}
	});
	en.run();
	EXPECT_EQ(frames, 7);
}

TEST(Wg2PostNative, FailedConstructorNeverPublishesOrDereferencesMembers) {
	struct Broken {
		decltype(Mk::ui::widget<mk::Label<"pending">>())::View pendingView;
		mk::Label<"pending">& pending;
		explicit Broken(Mk::window& w) : pendingView(w.mountLayout(Mk::ui::widget<mk::Label<"pending">>())), pending(pendingView.root()) {
			EXPECT_EQ(Mk::engine().getWindow(w.id()), nullptr);
			throw std::runtime_error("constructor");
		}
	};
	auto& en = Mk::engine();
	auto peer = en.create<DockedScreen>("peer");
	ASSERT_THROW((void)en.create<Broken>("broken"), std::runtime_error);
	EXPECT_TRUE(peer);
	peer.requestClose();
	en.run();
}

struct FailingFrameChild {
	static inline Mk::WindowId failed;
	static inline int destroyed{}, closing{};
	decltype(Mk::ui::widget<InvalidBranch<mk::Label<"nested">>>())::View rootView;
	InvalidBranch<mk::Label<"nested">>& root;
	explicit FailingFrameChild(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<InvalidBranch<mk::Label<"nested">>>())), root(rootView.root()) {
		failed = w.id();
		w.onClosing([] { ++closing; });
	}
	~FailingFrameChild() {
		EXPECT_FALSE(rootView.valid());
		++destroyed;
	}
};

TEST(Wg2PostNative, FrameMountFailureRetiresWithoutPublishingOrReusingSlot) {
	auto& en = Mk::engine();
	FailingFrameChild::destroyed = FailingFrameChild::closing = 0;
	auto peer = en.create<DockedScreen>("peer", 360, 240);
	Mk::WindowHandle<DockedScreen> survivor;
	auto& w = *peer.getWindow();
	w.setContinuousRendering(true);
	int frames{};
	w.onFrame([&] {
		if (++frames == 2) {
			const auto context = mk::backend::GetCurrentContext();
			EXPECT_THROW((void)peer.createChild<FailingFrameChild>("failed", Mk::Floating().size(320, 200)),
				std::runtime_error);
			EXPECT_EQ(mk::backend::GetCurrentContext(), context);
			EXPECT_TRUE(w.childrenIds().empty());
			EXPECT_FALSE(en.getWindow(FailingFrameChild::failed));
			EXPECT_EQ(FailingFrameChild::destroyed, 1);
			survivor = peer.createChild<DockedScreen>("next", Mk::Embedded::fill());
			EXPECT_NE(survivor.id().slot, FailingFrameChild::failed.slot);
			survivor.show();
		}
		if (frames == 6) {
			EXPECT_TRUE(survivor);
			EXPECT_FALSE(en.getWindow(FailingFrameChild::failed));
			peer.requestClose();
		}
	});
	peer.show();
	en.run();
	EXPECT_EQ(frames, 6);
	EXPECT_EQ(FailingFrameChild::destroyed, 1);
	EXPECT_EQ(FailingFrameChild::closing, 0);
}

TEST(Wg2PostNative, QuitCollectsRootDecisionsBeforeClosingAnything) {
	auto& en = Mk::engine();
	auto a = en.create<DockedScreen>("a");
	auto b = en.create<DockedScreen>("b");
	b.getWindow()->onCloseRequest([] { return Mk::CloseAction::Reject; });
	en.quit();
	EXPECT_TRUE(a && b);
	b.getWindow()->onCloseRequest({});
	en.quit();
	EXPECT_FALSE(a || b);
	en.run();
}

struct Lifecycle {
	decltype(Mk::ui::widget<mk::Label<"label">>())::View rootView;
	mk::Label<"label">& root;
	static inline std::string calls;
	char tag{};
	explicit Lifecycle(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<mk::Label<"label">>())), root(rootView.root()) {
		w.onShow([this] { onShow(); });
		w.onHide([this] { onHide(); });
		w.onResize([this](int width, int height) { onResize(width, height); });
	}
	void onShow() { calls += '+'; }
	void onHide() { calls += '-'; }
	void onResize(int w, int h) { if (w > 0 && h > 0) calls += 's'; }
	~Lifecycle() { calls += tag; }
};

TEST(Wg2PostNative, OwnedChildrenReleaseBeforeParentAndPeerSurvives) {
	auto& engine = Mk::engine();
	Lifecycle::calls.clear();
	auto host = engine.create<Lifecycle>("host", 300, 200);
	auto child = host.createChild<Lifecycle>("child", Mk::Floating().size(300, 200));
	auto peer = engine.create<Lifecycle>("peer", 300, 200);
	host.show(); child.show(); peer.show();
	host.get()->tag = 'A';
	child.get()->tag = 'B';
	peer.get()->tag = 'C';
	ASSERT_TRUE(host.getWindow()->post([=] {
		child.hide();
		EXPECT_TRUE(host.getWindow()->post([=] {
			EXPECT_NE(Lifecycle::calls.find('-'), std::string::npos);
			host.requestClose();
			EXPECT_FALSE(host);
			EXPECT_FALSE(child);
			EXPECT_TRUE(peer);
			peer.requestClose();
		}));
	}));
	engine.run();
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, '+'), 3);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 's'), 3);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 'C'), 1);
	EXPECT_EQ(std::ranges::count(Lifecycle::calls, 'A'), 1);
	EXPECT_LT(Lifecycle::calls.find('B'), Lifecycle::calls.find('A'));
	EXPECT_THROW((void)host.createChild<Lifecycle>("orphan", Mk::Embedded::fill()), std::invalid_argument);
}
} // namespace
