export module mkui:builder;
import std;
import :types;
import :layout;
import :widget;
import :controls;
import :window;

export namespace Mk::ui {

// 1. 让字符串字面量参与类型推导。
using namespace Mk::wg2;


template<FixedString Id>
consteval auto operator""_id() {
	return IdTag<Id>{};
}

// 2. 只有完整描述能进入布局。未指定子节点的容器仍处于构建阶段。
template<class S>
concept Spec = requires { typename detail::Storage<S>; };

// 常规叶控件直接携带借用字段，未绑定的控件维持原有存储大小。
template<class W, class First, class... R>
struct WidgetBinding {
	std::tuple<First*, R*...> sources;
private:
	friend struct detail::LayoutAccess;
	struct Storage : W, WidgetResource<ResourcePack<First, R...>> {};
	void apply(Storage& target) && {
		std::apply([&](auto*... args) { target.rebind(*args...); }, sources);
	}
};

template<class W>
struct WidgetSpec {
	template<FixedString Key, class First, class... R>
	requires (!std::is_pointer_v<First> && (!std::is_pointer_v<R> && ...))
	auto bind(IdTag<Key>, First& first, R&... more) && {
		static_assert(fixed_equal<Key, W::id>(), "MKUI: unknown resource target");
		return WidgetBinding<W, First, R...>{{std::addressof(first), std::addressof(more)...}};
	}

private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W&) && {}
};

template<class W>
constexpr auto widget() {
	return WidgetSpec<W>{};
}

// 叶控件由 ID 推导存储类型，定长文本框的容量由调用方指定。
template<FixedString Id> auto bulletText(IdTag<Id>) { return widget<BulletText<Id>>(); }
template<FixedString Id> auto checkBox(IdTag<Id>) { return widget<CheckBox<Id>>(); }
template<FixedString Id> auto checkboxFlags(IdTag<Id>) { return widget<CheckboxFlags<Id>>(); }
template<FixedString Id> auto childRegion(IdTag<Id>) { return widget<ChildRegion<Id>>(); }
template<FixedString Id> auto colorEdit3(IdTag<Id>) { return widget<ColorEdit3<Id>>(); }
template<FixedString Id> auto colorEdit4(IdTag<Id>) { return widget<ColorEdit4<Id>>(); }
template<FixedString Id> auto colorPicker3(IdTag<Id>) { return widget<ColorPicker3<Id>>(); }
template<FixedString Id> auto colorPicker4(IdTag<Id>) { return widget<ColorPicker4<Id>>(); }
template<FixedString Id> auto combo(IdTag<Id>) { return widget<Combo<Id>>(); }
template<FixedString Id> auto searchCombo(IdTag<Id>) { return widget<SearchCombo<Id>>(); }
template<FixedString Id> auto inputTextMultilineString(IdTag<Id>) { return widget<InputTextMultiline<Id, 0>>(); }
template<FixedString Id> auto dragF(IdTag<Id>) { return widget<DragF<Id>>(); }
template<FixedString Id> auto dragI(IdTag<Id>) { return widget<DragI<Id>>(); }
template<FixedString Id> auto ellipsisLabel(IdTag<Id>) { return widget<EllipsisLabel<Id>>(); }
template<FixedString Id> auto fnTable(IdTag<Id>) { return widget<FnTable<Id>>(); }
template<FixedString Id> auto image(IdTag<Id>) { return widget<Image<Id>>(); }
template<FixedString Id> auto imageButton(IdTag<Id>) { return widget<ImageButton<Id>>(); }
template<FixedString Id> auto inputDouble(IdTag<Id>) { return widget<InputDouble<Id>>(); }
template<FixedString Id> auto inputFloat(IdTag<Id>) { return widget<InputFloat<Id>>(); }
template<FixedString Id> auto inputFloat2(IdTag<Id>) { return widget<InputFloat2<Id>>(); }
template<FixedString Id> auto inputInt(IdTag<Id>) { return widget<InputInt<Id>>(); }
template<FixedString Id> auto inputInt2(IdTag<Id>) { return widget<InputInt2<Id>>(); }
template<FixedString Id> auto inputTextString(IdTag<Id>) { return widget<InputTextString<Id>>(); }
template<FixedString Id> auto labelText(IdTag<Id>) { return widget<LabelText<Id>>(); }
template<FixedString Id> auto listBox(IdTag<Id>) { return widget<ListBox<Id>>(); }
template<FixedString Id> auto menuItem(IdTag<Id>) { return widget<MenuItem<Id>>(); }
template<FixedString Id> auto plotLines(IdTag<Id>) { return widget<PlotLines<Id>>(); }
template<FixedString Id> auto radioButton(IdTag<Id>) { return widget<RadioButton<Id>>(); }
template<FixedString Id> auto radioGroup(IdTag<Id>) { return widget<RadioGroup<Id>>(); }
template<FixedString Id> auto rule(IdTag<Id>) { return widget<Rule<Id>>(); }
template<FixedString Id> auto runtimeGrid(IdTag<Id>) { return widget<RuntimeGrid<Id>>(); }
template<FixedString Id> auto runtimeList(IdTag<Id>) { return widget<RuntimeList<Id>>(); }
template<FixedString Id> auto runtimeTabs(IdTag<Id>) { return widget<RuntimeTabs<Id>>(); }
template<FixedString Id> auto selectable(IdTag<Id>) { return widget<Selectable<Id>>(); }
template<FixedString Id> auto separator(IdTag<Id>) { return widget<Separator<Id>>(); }
template<FixedString Id> auto separatorText(IdTag<Id>) { return widget<SeparatorText<Id>>(); }
template<FixedString Id> auto sliderAngle(IdTag<Id>) { return widget<SliderAngle<Id>>(); }
template<FixedString Id> auto sliderF(IdTag<Id>) { return widget<SliderF<Id>>(); }
template<FixedString Id> auto sliderInt(IdTag<Id>) { return widget<SliderInt<Id>>(); }
template<FixedString Id> auto smallButton(IdTag<Id>) { return widget<SmallButton<Id>>(); }
template<FixedString Id> auto spacer(IdTag<Id>) { return widget<Spacer<Id>>(); }
template<FixedString Id> auto tabItemButton(IdTag<Id>) { return widget<TabItemButton<Id>>(); }
template<FixedString Id> auto textColored(IdTag<Id>) { return widget<TextColored<Id>>(); }
template<FixedString Id> auto textTable(IdTag<Id>) { return widget<TextTable<Id>>(); }
template<FixedString Id> auto textWrapped(IdTag<Id>) { return widget<TextWrapped<Id>>(); }
template<FixedString Id> auto virtualList(IdTag<Id>) { return widget<VirtualList<Id>>(); }
template<std::size_t Capacity, FixedString Id>
auto inputText(IdTag<Id>) { return widget<InputText<Id, Capacity>>(); }

// 3. 文案由描述持有，装配时移交给实际控件。
template<class W, class... R>
struct BoundSpec {
	std::tuple<R*...> sources;
	std::string text;
private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		std::apply([&](auto*... args) { target.rebind(*args...); }, sources);
		if constexpr (requires { target.text = std::move(text); }) target.text = std::move(text);
		else if constexpr (requires { target.label = std::move(text); }) target.label = std::move(text);
	}
};

template<class W, class... R> struct Source;
template<FixedString Id, class... R>
struct Source<Label<Id>, R...> {
	static_assert(sizeof...(R) == 1 && (std::convertible_to<R&, std::string_view> && ...),
		"MKUI: a label reads a single string resource");
	using Type = Label<Id, R...>;
};
template<FixedString Id, class First, class... R>
struct Source<Button<Id>, First, R...> {
	using Type = Button<Id, std::function<void()>, wg2::ResourcePack<First, R...>>;
};
template<FixedString Id, class... R>
struct Source<ProgressBar<Id>, R...> {
	static_assert(sizeof...(R) == 1 && (std::convertible_to<R&, float> && ...),
		"MKUI: a progress bar reads a single number");
	using Type = ProgressBar<Id, R...>;
};

template<class W>
struct CaptionSpec {
	std::string text;
	template<FixedString Key, class... R>
	requires (sizeof...(R) > 0 && (!std::is_pointer_v<R> && ...))
	auto bind(IdTag<Key>, R&... args) && {
		static_assert(fixed_equal<Key, W::id>(), "MKUI: unknown resource target");
		return BoundSpec<typename Source<W, R...>::Type, R...>{{std::addressof(args)...}, std::move(text)};
	}
private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		if constexpr (requires { &W::text; }) target.text = std::move(text);
		else if constexpr (requires { &W::label; }) target.label = std::move(text);
	}
};

template<FixedString Id> auto label(IdTag<Id>, std::string text) {
	return CaptionSpec<Label<Id>>{std::move(text)};
}
template<FixedString Id> auto button(IdTag<Id>, std::string text) {
	return CaptionSpec<Button<Id>>{std::move(text)};
}
template<FixedString Key> auto progressBar(IdTag<Key>) {
	return CaptionSpec<ProgressBar<Key>>{};
}

template<class W, class... Others>
consteval bool distinctId() {
	if constexpr (requires { W::id; }) {
		if constexpr (W::id.size > 0)
			return (!wg2::detail::childIdMatches<Others, W::id>() && ...);
	}
	return true;
}

template<class... Widgets>
consteval bool uniqueChildren() {
	if constexpr (sizeof...(Widgets) < 2) return true;
	else return []<class First, class... Rest>(std::tuple<First, Rest...>*) {
		return distinctId<First, Rest...>() && uniqueChildren<Rest...>();
	}(static_cast<std::tuple<Widgets...>*>(nullptr));
}

// 片段只拼接描述，在检查同级 ID 前展开。
template<class... Specs>
struct Fragment { std::tuple<Specs...> items; };

template<Spec S> auto sequence(S&& value) { return std::tuple<S>{std::move(value)}; }
template<class... S> auto sequence(Fragment<S...>&& value) { return std::move(value.items); }
template<class... S>
auto fragment(S... values) {
	return Fragment{std::tuple_cat(sequence(std::move(values))...)};
}

template<FixedString Id, class S, class... R>
auto bindOne(S&& node, R&... args) {
	if constexpr (wg2::detail::matchesIn<Id, detail::Storage<S>>() > 0)
		return std::move(node).bind(IdTag<Id>{}, args...);
	else return std::move(node);
}

template<template<FixedString, class...> class Box, FixedString Id, Spec... S>
struct BoxSpec {
	float gap, inset;
	std::tuple<S...> nodes;
	template<FixedString Key, class... R> requires (sizeof...(R) > 0 && (!std::is_pointer_v<R> && ...))
	auto bind(IdTag<Key>, R&... args) && {
		static_assert((wg2::detail::matchesIn<Key, detail::Storage<S>>() + ... + 0) == 1,
			"MKUI: bind needs a unique descendant id");
		return std::apply([&](auto&... node) {
			return BoxSpec<Box, Id, decltype(bindOne<Key>(std::move(node), args...))...>{
				gap, inset, {bindOne<Key>(std::move(node), args...)...}};
		}, nodes);
	}
private:
	friend struct detail::LayoutAccess;
	using Storage = Box<Id, void, detail::Storage<S>...>;
	void apply(Storage& target) && {
		target.marginX = target.marginY = inset;
		if constexpr (requires { target.spacing; }) target.spacing = gap;
		detail::LayoutAccess::fill(nodes, target.children);
	}
};

template<template<FixedString, class...> class Box, FixedString Id>
struct BoxBuilder {
	float gap = -1.0f;
	float inset = -1.0f;
	[[nodiscard]] constexpr BoxBuilder margin(float value) const { return {gap, value}; }
	[[nodiscard]] constexpr BoxBuilder spacing(float value) const
		requires requires(Box<Id, void>& box) { box.spacing; }
	{ return {value, inset}; }

	template<class... S>
	[[nodiscard]] auto children(S... specs) const {
		auto pack = fragment(std::move(specs)...);
		return std::apply([&]<class... V>(V&... nodes) {
			static_assert(uniqueChildren<detail::Storage<V>...>(), "MKUI: duplicate sibling id");
			return BoxSpec<Box, Id, V...>{gap, inset, {std::move(nodes)...}};
		}, pack.items);
	}
};

template<FixedString Id> constexpr auto column(IdTag<Id>) { return BoxBuilder<BasicVBox, Id>{}; }
template<FixedString Id> constexpr auto row(IdTag<Id>) { return BoxBuilder<BasicHBox, Id>{}; }
template<FixedString Id> constexpr auto overlay(IdTag<Id>) { return BoxBuilder<BasicOverlay, Id>{}; }

// 5. Card 只有一个 child，类型签名直接约束子项数。
template<class W, Spec S>
struct CardSpec {
	template<FixedString Key, class... R>
	auto bind(IdTag<Key> key, R&... values) && {
		auto bound = std::move(content).bind(key, values...);
		using Target = Card<W::id, detail::Storage<decltype(bound)>>;
		return CardSpec<Target, decltype(bound)>{inset, pad, std::move(bound)};
	}

	float inset;
	float pad;
	S content;

private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		target.marginX = target.marginY = inset;
		target.paddingX = target.paddingY = pad;
		detail::LayoutAccess::construct(std::move(content), target.child);
	}
};

template<FixedString Id>
struct CardBuilder {
	float inset = -1.0f;
	float pad = -1.0f;

	[[nodiscard]] constexpr CardBuilder margin(float value) const {
		return {value, pad};
	}

	[[nodiscard]] constexpr CardBuilder padding(float value) const {
		return {inset, value};
	}

	template<Spec S>
	[[nodiscard]] auto child(S content) const {
		using W = Card<Id, detail::Storage<S>>;
		return CardSpec<W, S>{inset, pad, std::move(content)};
	}
};

template<FixedString Id>
constexpr auto card(IdTag<Id>) {
	return CardBuilder<Id>{};
}

// 复合组件的内嵌子树在成员地址上一次构造，随上层根统一挂载。
template<Spec S>
struct Part : detail::Storage<S> {
	explicit Part(S spec) { detail::LayoutAccess::construct(std::move(spec), *this); }
};
template<Spec S>
auto part(S spec) { return Part<S>(std::move(spec)); }

// 扩展容器分别持有一个子节点或一组静态子节点。
template<template<FixedString, class...> class Wrapper, FixedString Id, Spec S>
struct ChildSpec {
	S content;
	template<FixedString Key, class... R>
	auto bind(IdTag<Key> key, R&... args) && {
		auto bound = std::move(content).bind(key, args...);
		return ChildSpec<Wrapper, Id, decltype(bound)>{std::move(bound)};
	}
private:
	friend struct detail::LayoutAccess;
	using Storage = Wrapper<Id, detail::Storage<S>>;
	void apply(Storage& target) && { detail::LayoutAccess::construct(std::move(content), target.child); }
};

template<template<FixedString, class...> class Container, FixedString Id, Spec... S>
struct ChildrenSpec {
	static_assert(uniqueChildren<detail::Storage<S>...>(), "MKUI: duplicate sibling id");
	std::tuple<S...> nodes;
	template<FixedString Key, class... R>
	auto bind(IdTag<Key>, R&... args) && {
		static_assert((wg2::detail::matchesIn<Key, detail::Storage<S>>() + ... + 0) == 1,
			"MKUI: bind needs a unique descendant id");
		return std::apply([&](auto&... node) {
			return ChildrenSpec<Container, Id, decltype(bindOne<Key>(std::move(node), args...))...>{
				{bindOne<Key>(std::move(node), args...)...}};
		}, nodes);
	}
private:
	friend struct detail::LayoutAccess;
	using Storage = Container<Id, detail::Storage<S>...>;
	void apply(Storage& target) && {
		detail::LayoutAccess::fill(nodes, target.children);
	}
};

template<FixedString Key, Spec S>
auto collapsing(IdTag<Key>, S spec) {
	return ChildSpec<Collapsing, Key, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto colored(IdTag<Key>, S spec) {
	return ChildSpec<Colored, Key, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto indent(IdTag<Key>, S spec) {
	return ChildSpec<Indent, Key, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto itemWidth(IdTag<Key>, S spec) {
	return ChildSpec<ItemWidth, Key, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto offset(IdTag<Key>, S spec) {
	return ChildSpec<Offset, Key, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto tooltip(IdTag<Key>, S spec) {
	return ChildSpec<Tooltip, Key, S>{std::move(spec)};
}

template<FixedString Key, Spec... S>
auto grid(IdTag<Key>, S... specs) {
	return ChildrenSpec<Grid, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto menuBar(IdTag<Key>, S... specs) {
	return ChildrenSpec<MenuBar, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto menu(IdTag<Key>, S... specs) {
	return ChildrenSpec<Menu, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto popup(IdTag<Key>, S... specs) {
	return ChildrenSpec<Popup, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto popupModal(IdTag<Key>, S... specs) {
	return ChildrenSpec<PopupModal, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto scroll(IdTag<Key>, S... specs) {
	return ChildrenSpec<SubWindow, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tab(IdTag<Key>, S... specs) {
	return ChildrenSpec<Tab, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tabBar(IdTag<Key>, S... specs) {
	return ChildrenSpec<TabBar, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tree(IdTag<Key>, S... specs) {
	return ChildrenSpec<Tree, Key, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto wrap(IdTag<Key>, S... specs) {
	return ChildrenSpec<Wrap, Key, S...>{{std::move(specs)...}};
}

// 组件与其局部根共用一个稳定存储单元。挂接完成后只执行一次连接。
template<FixedString Key, class C, class... R>
struct PanelNode {
	static constexpr auto id = Key;
	std::optional<C> panel;
	detail::Storage<decltype(std::declval<C&>().layout())> root;
	std::tuple<R*...> connections{};
	ChromeSlot chromeSlot{};
	C& panelObject() { return *panel; }
	const C& panelObject() const { return *panel; }
	void activatePanel(WindowCore* owner) {
		if (!owner) throw std::logic_error("MKUI: component requires a window");
		if constexpr (requires { panel->ui.attach(*owner, root); }) panel->ui.attach(*owner, root);
		if constexpr (requires { panel->init(); }) panel->init();
		if constexpr (sizeof...(R) != 0) {
			std::apply([&](auto*... values) { panel->connect(*values...); }, connections);
			connections = {};
		}
	}
};

template<FixedString Key, class C, class... R>
struct ComponentSpec {
	C instance;
	std::tuple<R*...> connections;
	template<class... Args>
	requires (sizeof...(R) == 0 && sizeof...(Args) > 0 && (!std::is_pointer_v<Args> && ...) &&
		requires(C& c, Args&... a) { c.connect(a...); })
	auto connect(Args&... args) && {
		return ComponentSpec<Key, C, Args...>{std::move(instance), {std::addressof(args)...}};
	}
private:
	friend struct detail::LayoutAccess;
	using Storage = PanelNode<Key, C, R...>;
	void apply(Storage& target) && {
		target.panel.emplace(std::move(instance));
		target.connections = connections;
		detail::LayoutAccess::construct(target.panel->layout(), target.root);
	}
};

template<FixedString Key, class C> requires requires(C& c) { c.layout(); }
auto component(IdTag<Key>, C value) {
	return ComponentSpec<Key, C>{std::move(value), {}};
}

// 自定义控件在最终位置构造。工厂只在装配时调用一次。
template<FixedString Key, class Factory>
struct CustomSpec {
	using Value = std::invoke_result_t<Factory&>;
	static_assert(std::is_object_v<Value> && StaticWidget<Value>, "MKUI: factory must return a widget by value");

	Factory factory;

	// 延迟到 emplace 内部才调用工厂，避免临时组件的移动、赋值及地址变化。
	struct Initializer {
		Factory& factory;
		operator Value() const { return std::invoke(factory); }
	};
private:
	friend struct detail::LayoutAccess;
	using Storage = wg2::detail::ComponentStorage<Key, Value>;
	void apply(Storage& target) && { target.value.emplace(Initializer{factory}); }
};

template<FixedString Key, class Factory>
auto customWidget(IdTag<Key>, Factory factory) {
	return CustomSpec<Key, Factory>{std::move(factory)};
}

template<FixedString Key, class F>
auto drawWith(IdTag<Key> key, F fn) {
	return customWidget(key, [draw = std::move(fn)]() mutable { return FnWidget<Key, F>(std::move(draw)); });
}

template<FixedString Key, Spec S>
struct PageSpec {
	struct Entry {
		static constexpr auto id = Key;
		std::string title;
		detail::Storage<S> root;
	};
	std::string title;
	S content;
private:
	friend struct detail::LayoutAccess;
	void apply(Entry& item) && {
		item.title = std::move(title);
		detail::LayoutAccess::construct(std::move(content), item.root);
	}
};

template<FixedString Key, Spec S>
auto page(IdTag<Key>, std::string title, S spec) {
	return PageSpec<Key, S>{std::move(title), std::move(spec)};
}

template<FixedString Key, class... P>
struct GroupSpec {
	struct Entry {
		static constexpr auto id = Key;
		std::string groupTitle;
		std::tuple<typename P::Entry...> children;
	};
	std::string title;
	std::tuple<P...> entries;
private:
	friend struct detail::LayoutAccess;
	void apply(Entry& item) && {
		item.groupTitle = std::move(title);
		detail::LayoutAccess::fill(entries, item.children);
	}
};
template<FixedString Key>
struct GroupBuilder {
	std::string title;
	template<class... P> auto pages(P... p) && {
		static_assert(uniqueChildren<typename P::Entry...>(), "MKUI: duplicate page id");
		return GroupSpec<Key, P...>{std::move(title), std::tuple<P...>{std::move(p)...}};
	}
};
template<FixedString Key>
auto pageGroup(IdTag<Key>, std::string title) { return GroupBuilder<Key>{std::move(title)}; }

template<FixedString Key, class... P>
struct PageBookSpec {

	std::tuple<P...> entries;
private:
	friend struct detail::LayoutAccess;
	using Storage = PageBook<Key, EmptyFooter, void, std::tuple<typename P::Entry...>>;
	void apply(Storage& book) && { detail::LayoutAccess::fill(entries, book.pages); }
};
template<FixedString Key>
struct PageBookBuilder {
	template<class... P> auto pages(P... p) const {
		static_assert(uniqueChildren<typename P::Entry...>(), "MKUI: duplicate page id");
		return PageBookSpec<Key, P...>{std::tuple<P...>{std::move(p)...}};
	}
};
template<FixedString Key>
auto pageBook(IdTag<Key>) { return PageBookBuilder<Key>{}; }

} // namespace Mk::ui
