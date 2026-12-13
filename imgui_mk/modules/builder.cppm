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

template<class W>
using ViewFor = detail::LayoutView<W>;

template<FixedString Id>
consteval auto operator""_id() {
	return IdTag<Id>{};
}

// 2. 只有完整描述能进入布局。未指定子节点的容器仍处于构建阶段。
template<class S>
concept Spec = requires { typename S::View; typename detail::Storage<S>; };

// 已有组件可以直接加入树，沿用组件自身的默认配置。
template<class W>
struct WidgetSpec {
	using View = ViewFor<W>;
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
template<FixedString Id> auto dragF(IdTag<Id>) { return widget<DragF<Id>>(); }
template<FixedString Id> auto dragI(IdTag<Id>) { return widget<DragI<Id>>(); }
template<class R = void, FixedString Id> auto ellipsisLabel(IdTag<Id>) { return widget<EllipsisLabel<Id, R>>(); }
template<FixedString Id> auto fnTable(IdTag<Id>) { return widget<FnTable<Id>>(); }
template<FixedString Id> auto image(IdTag<Id>) { return widget<Image<Id>>(); }
template<FixedString Id> auto imageButton(IdTag<Id>) { return widget<ImageButton<Id>>(); }
template<FixedString Id> auto inputDouble(IdTag<Id>) { return widget<InputDouble<Id>>(); }
template<FixedString Id> auto inputFloat(IdTag<Id>) { return widget<InputFloat<Id>>(); }
template<FixedString Id> auto inputFloat2(IdTag<Id>) { return widget<InputFloat2<Id>>(); }
template<FixedString Id> auto inputInt(IdTag<Id>) { return widget<InputInt<Id>>(); }
template<FixedString Id> auto inputInt2(IdTag<Id>) { return widget<InputInt2<Id>>(); }
template<FixedString Id> auto inputTextString(IdTag<Id>) { return widget<InputTextString<Id>>(); }
template<class R = void, FixedString Id> auto labelText(IdTag<Id>) { return widget<LabelText<Id, R>>(); }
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
template<class W, class R>
struct BorrowSpec {
	using View = ViewFor<W>;
	R* object;
	std::string text;
private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		target.rebind(*object);
		if constexpr (requires { target.text = std::move(text); }) target.text = std::move(text);
		else if constexpr (requires { target.label = std::move(text); }) target.label = std::move(text);
	}
};

template<class W>
struct CaptionSpec {
	using View = ViewFor<W>;
	std::string text;

private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		if constexpr (requires { &W::text; }) target.text = std::move(text);
		else target.label = std::move(text);
	}
public:
	template<class R> requires (!std::is_pointer_v<R>)
	auto borrow(R& obj) && {
		if constexpr (requires { &W::text; })
			return BorrowSpec<Label<W::id, R>, R>{&obj, std::move(text)};
		else
			return BorrowSpec<Button<W::id, std::function<void()>, R>, R>{&obj, std::move(text)};
	}
};

template<class R = void, FixedString Id>
auto label(IdTag<Id>, std::string text) {
	using W = Label<Id, R>;
	return CaptionSpec<W>{std::move(text)};
}

template<class R = void, FixedString Id>
auto button(IdTag<Id>, std::string text) {
	using W = Button<Id, std::function<void()>, R>;
	return CaptionSpec<W>{std::move(text)};
}

template<FixedString Key>
struct ProgressSpec : WidgetSpec<ProgressBar<Key>> {
	template<class R> requires (!std::is_pointer_v<R>)
	auto borrow(R& obj) && { return BorrowSpec<ProgressBar<Key, R>, R>{&obj, {}}; }
};

template<FixedString Key>
auto progressBar(IdTag<Key>) { return ProgressSpec<Key>{}; }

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

// 4. 用同一组下标将子描述和真实子控件配对。
template<class W, class R, Spec... S>
struct BoxSpec {
	using View = ViewFor<W>;
	float gap;
	float inset;
	std::tuple<S...> nodes;
	R* resource{};

private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		if constexpr (!std::is_void_v<R>) if (resource) target.rebind(*resource);
		target.marginX = target.marginY = inset;
		if constexpr (requires { target.spacing; }) {
			target.spacing = gap;
		}

		detail::LayoutAccess::fill(nodes, target.children);
	}
};

template<template<FixedString, class...> class Box, FixedString Id, class R>
struct BoxBuilder {
	template<class T> requires (!std::is_pointer_v<T>)
	auto borrow(T& obj) const { return BoxBuilder<Box, Id, T>{gap, inset, &obj}; }
	float gap = -1.0f;
	float inset = -1.0f;
	R* resource{};

	[[nodiscard]] constexpr BoxBuilder margin(float value) const {
		return {gap, value, resource};
	}

	// VBox 和 HBox 支持 spacing，Overlay 没有此属性。
	[[nodiscard]] constexpr BoxBuilder spacing(float value) const
		requires requires(Box<Id, R>& box) { box.spacing; }
	{
		return {value, inset, resource};
	}

	template<Spec... S>
	[[nodiscard]] auto children(S... specs) const {
		static_assert(uniqueChildren<detail::Storage<S>...>(), "MKUI: duplicate sibling id");
		using W = Box<Id, R, detail::Storage<S>...>;
		return BoxSpec<W, R, S...>{
			gap, inset, std::tuple<S...>{std::move(specs)...}, resource
		};
	}
};

template<class R = void, FixedString Id>
constexpr auto column(IdTag<Id>) {
	return BoxBuilder<BasicVBox, Id, R>{};
}

template<class R = void, FixedString Id>
constexpr auto row(IdTag<Id>) {
	return BoxBuilder<BasicHBox, Id, R>{};
}

template<class R = void, FixedString Id>
constexpr auto overlay(IdTag<Id>) {
	return BoxBuilder<BasicOverlay, Id, R>{};
}

// 5. Card 只有一个 child，类型签名直接约束子项数。
template<class W, Spec S>
struct CardSpec {
	using View = ViewFor<W>;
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

template<FixedString Id, class R>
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
		using W = Card<Id, detail::Storage<S>, R>;
		return CardSpec<W, S>{inset, pad, std::move(content)};
	}
};

template<class R = void, FixedString Id>
constexpr auto card(IdTag<Id>) {
	return CardBuilder<Id, R>{};
}

// 复合组件的内嵌子树在成员地址上一次构造，随上层根统一挂载。
template<Spec S>
struct Part : detail::Storage<S> {
	explicit Part(S spec) { detail::LayoutAccess::construct(std::move(spec), *this); }
};
template<Spec S>
auto part(S spec) { return Part<S>(std::move(spec)); }

// 扩展容器分别持有一个子节点或一组静态子节点。
template<class W, Spec S>
struct ChildSpec {
	using View = ViewFor<W>;
	S content;
private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && { detail::LayoutAccess::construct(std::move(content), target.child); }
};

template<class W, Spec... S>
struct ChildrenSpec {
	using View = ViewFor<W>;
	static_assert(uniqueChildren<detail::Storage<S>...>(), "MKUI: duplicate sibling id");
	std::tuple<S...> nodes;
private:
	friend struct detail::LayoutAccess;
	using Storage = W;
	void apply(W& target) && {
		detail::LayoutAccess::fill(nodes, target.children);
	}
};

template<FixedString Key, Spec S>
auto collapsing(IdTag<Key>, S spec) {
	return ChildSpec<Collapsing<Key, detail::Storage<S>>, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto colored(IdTag<Key>, S spec) {
	return ChildSpec<Colored<Key, detail::Storage<S>>, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto indent(IdTag<Key>, S spec) {
	return ChildSpec<Indent<Key, detail::Storage<S>>, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto itemWidth(IdTag<Key>, S spec) {
	return ChildSpec<ItemWidth<Key, detail::Storage<S>>, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto offset(IdTag<Key>, S spec) {
	return ChildSpec<Offset<Key, detail::Storage<S>>, S>{std::move(spec)};
}
template<FixedString Key, Spec S>
auto tooltip(IdTag<Key>, S spec) {
	return ChildSpec<Tooltip<Key, detail::Storage<S>>, S>{std::move(spec)};
}

template<FixedString Key, Spec... S>
auto grid(IdTag<Key>, S... specs) {
	return ChildrenSpec<Grid<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto menuBar(IdTag<Key>, S... specs) {
	return ChildrenSpec<MenuBar<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto menu(IdTag<Key>, S... specs) {
	return ChildrenSpec<Menu<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto popup(IdTag<Key>, S... specs) {
	return ChildrenSpec<Popup<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto popupModal(IdTag<Key>, S... specs) {
	return ChildrenSpec<PopupModal<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto scroll(IdTag<Key>, S... specs) {
	return ChildrenSpec<SubWindow<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tab(IdTag<Key>, S... specs) {
	return ChildrenSpec<Tab<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tabBar(IdTag<Key>, S... specs) {
	return ChildrenSpec<TabBar<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto tree(IdTag<Key>, S... specs) {
	return ChildrenSpec<Tree<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}
template<FixedString Key, Spec... S>
auto wrap(IdTag<Key>, S... specs) {
	return ChildrenSpec<Wrap<Key, detail::Storage<S>...>, S...>{{std::move(specs)...}};
}

// 自定义控件在最终位置构造。工厂只在装配时调用一次。
template<FixedString Key, class Factory>
struct ComponentSpec {
	using Value = std::invoke_result_t<Factory&>;
	static_assert(std::is_object_v<Value> && StaticWidget<Value>, "MKUI: factory must return a widget by value");
	using View = ViewFor<Value>;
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
auto component(IdTag<Key>, Factory factory) {
	return ComponentSpec<Key, Factory>{std::move(factory)};
}

template<FixedString Key, class F>
auto drawWith(IdTag<Key> key, F fn) {
	return component(key, [draw = std::move(fn)]() mutable { return FnWidget<Key, F>(std::move(draw)); });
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
	using View = ViewFor<PageBook<Key, EmptyFooter, void, std::tuple<typename P::Entry...>>>;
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
