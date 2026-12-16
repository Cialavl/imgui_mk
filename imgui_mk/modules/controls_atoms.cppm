export module mkui:controls_atoms;
import std;
import :types;
import :backend;
import :widget;

// Mk::wg2 基础原子控件：直接 template struct，无 Node、无函数指针表。
//
// 由 imgui_mk/include/imgui_mk/ui/wg2/basic_widgets.h 迁移：公开 API 的类型名、
// 成员名、模板参数、函数名与语义保持不变，只把原生类型/调用换成框架类型与 backend:: 入口。

export namespace Mk::wg2 {

template<FixedString Id, class R = void>
struct Label : public WidgetResource<R> {
	static constexpr auto layoutRole = LayoutRole::Text;
	static constexpr auto id = Id;

	Property<std::string, Dirty::Measure> text;
	// 拉取式文本：每帧取（标题/状态这类随外部状态变化的文本）
	void bindProperties(detail::PropertyLink link) { link(text, textFn, textColor); }
	Property<std::function<std::string()>, Dirty::Measure> textFn;
	Property<std::optional<ColorSlot>, Dirty::Paint> textColor;   // 空 = 默认；否则用该主题色槽（随主题变化）

	Label() = default;
	Label(std::string t) : text(std::move(t)) {}

	bool stableHint() const { return !textFn; }
	std::string_view caption() const {
		if constexpr (!std::is_void_v<R> && requires { std::string_view{*this->resource()}; }) {
			if (auto* source = this->resource()) return *source;
		}
		return snapshot.read(text.get(), textFn.get());
	}

	Size hint(const Size&) const {
		const auto s = detail::cachedTextSize(caption());
		return {s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const auto shown = caption();
		// 旧实现把 textColor 指向的主题色取出来压到 Text 槽（不是压同名槽），这里保持同样语义：
		// 目标槽固定为 Text，*textColor 只决定取哪个主题色。
		if (textColor.get()) backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(*textColor.get()));
		// 容器给了宽度时按宽度省略，避免长文本被右缘硬切（r.w == 0 为流式上下文，原样输出）
		if (r.w > 0.0f && detail::cachedTextSize(shown).x > r.w) {
			const std::string clipped = detail::ellipsize(shown, r.w);
			backend::TextUnformatted(clipped);
		}
		else {
			backend::TextUnformatted(shown);
		}
		if (textColor.get()) backend::PopStyleColor();
	}
	// 几何缓存签名：静态文案才有意义（textFn 是每帧拉取的动态文本，缓存必然 miss）
	std::uint64_t cacheSignature() const {
		if (textFn) return 0;
		const std::uint64_t colorTag = textColor.get()
			? static_cast<std::uint64_t>(static_cast<int>(*textColor.get())) + 1ull
			: 0ull;
		return hashText(caption()) ^ (colorTag * 2654435761ull);
	}
	detail::TextSnapshot snapshot;
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

struct ButtonAction : std::function<void()> {
	using std::function<void()>::function;
	using std::function<void()>::operator=;
	using std::function<void()>::operator();
	ButtonAction() = default;
	ButtonAction(std::function<void()> fn) : std::function<void()>(std::move(fn)) {}
	void operator()(std::function<void()> fn) { *this = std::move(fn); }
};

template<FixedString Id, class Click = std::function<void()>, class R = void>
requires std::invocable<Click&>
struct Button : public WidgetResource<R> {
	static constexpr auto layoutRole = LayoutRole::Button;
	static constexpr auto id = Id;

	Property<std::string, Dirty::Measure> label;
	std::conditional_t<std::same_as<Click, std::function<void()>>, ButtonAction, Click> onClick{};
	void bindProperties(detail::PropertyLink link) { link(label); }
	bool stableHint() const { return true; }

	Button() requires std::default_initializable<Click> = default;
	Button(std::string l, Click cb = {})
		: label(std::move(l)), onClick(std::move(cb)) {}


	Size hint(const Size&) const {
		const Vec2 s = detail::cachedTextSize(label, true);
		const backend::StyleSnapshot st = backend::Style();
		return Size{
			s.x + st.framePadding.x * 2.0f,
			backend::GetFrameHeight()
		};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		// 显式约束的轴（固定尺寸 / 窗口 Fill·Between 跨度）按布局矩形绘制与命中：
		// 一个固定 120×36 的按钮在整个可见矩形内都能点击（含文字右侧留白）；
		// 自然尺寸按钮即使布局给了剩余空间也维持原有绘制/点击尺寸。
		const detail::SizeAuthority authority = detail::drawSizeAuthority();
		Vec2 size{}; // 菜单等流式上下文由后端决定自然尺寸。
		if (r.w > 0 && r.h > 0) {
			const auto natural = hint({});
			size.x = authority.width ? r.w : std::min(r.w, natural.w);
			size.y = authority.height ? r.h : std::min(r.h, natural.h);
		}
		if (!backend::Button(label, size)) return;
		if constexpr (requires { onClick == nullptr; }) {
			if (onClick == nullptr) return;
		}
		onClick();
	}
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 构造时确定回调：按钮按值持有具体类型，可直接调用捕获 lambda。
template<FixedString Id, class R = void, class F>
auto makeButton(std::string label, F&& onClick) {
	return Button<Id, std::decay_t<F>, R>{std::move(label), std::forward<F>(onClick)};
}

template<FixedString Id, class R = void>
struct TextColored : public WidgetResource<R> {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(text, color); }
	Property<std::string, Dirty::Measure> text;
	Property<Vec4, Dirty::Paint> color{Vec4{0.92f, 0.92f, 0.94f, 1.0f}};

	TextColored() = default;
	TextColored(std::string t, Vec4 c = {0.92f, 0.92f, 0.94f, 1.0f})
		: text(std::move(t)), color(c) {}

	Size hint(const Size&) const {
		const Vec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::TextColored(color, text);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Separator;

template<FixedString Id, class R, class... Bases>
struct Separator<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Size hint(const Size&) const {
		return Size{0.0f, backend::Style().itemSpacing.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::Separator();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct InvisibleButton;

template<FixedString Id, class R, class... Bases>
struct InvisibleButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Button;
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(idname, size, flags); }
	Property<std::string, Dirty::Paint> idname;
	Property<Vec2, Dirty::Measure> size{Vec2{64.0f, 24.0f}};
	Property<ButtonFlags, Dirty::Paint> flags{0};
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{size.get().x, size.get().y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const auto authority = detail::drawSizeAuthority();
		const Vec2 hit{authority.width ? r.w : size.get().x, authority.height ? r.h : size.get().y};
		if (!(hit.x > 0 && hit.y > 0)) { backend::Dummy({}); return; }
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (backend::InvisibleButton(cid, hit, flags) && onClick) onClick();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ArrowButton;

template<FixedString Id, class R, class... Bases>
struct ArrowButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(idname, direction); }
	Property<std::string, Dirty::Paint> idname;
	Property<Dir, Dirty::Paint> direction{Dir::Right};
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{backend::GetFrameHeight(), backend::GetFrameHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (backend::ArrowButton(cid, direction) && onClick) onClick();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct TextLink;

template<FixedString Id, class R, class... Bases>
struct TextLink<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(label); }
	Property<std::string, Dirty::Measure> label;
	std::function<void()> onClick;

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { if (backend::TextLink(label) && onClick) onClick(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct TextLinkOpenURL;

template<FixedString Id, class R, class... Bases>
struct TextLinkOpenURL<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(label, url); }
	Property<std::string, Dirty::Measure> label;
	Property<std::string, Dirty::Paint> url;   // 空 = 以 label 作为 URL

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::TextLinkOpenURL(label, url); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct TextDisabled;

template<FixedString Id, class R, class... Bases>
struct TextDisabled<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(text); }
	Property<std::string, Dirty::Measure> text;

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(text); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::TextDisabled(text); }
	std::uint64_t cacheSignature() const { return hashText(text); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Bullet;

template<FixedString Id, class R, class... Bases>
struct Bullet<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{backend::GetTreeNodeToLabelSpacing(), backend::GetTextLineHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::Bullet(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 裸绘制桥：把普通 callable 包装成静态控件（可再被 AnyWidget::own 包装）
template<FixedString Id, class F, class R = void>
struct FnWidget : public WidgetResource<R> {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(fn); }
	Property<F, Dirty::Paint, FnWidget> fn;

	FnWidget() = default;
	FnWidget(F f) : fn(std::move(f)) {}

	// 裸绘制默认占一行高：hint 为 0 时容器会给 0 高度，绘制内容会盖到下一个控件上
	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{Policy::Expanding, Policy::Preferred}; }

	void draw(const Rect& r) {
		backend::SetCursorPos(Vec2{r.x, r.y});
		fn.edit()();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 弹性空白：HBox 里推挤后续控件到右端；width>0 时固定宽
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Spacer;

template<FixedString Id, class R, class... Bases>
struct Spacer<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(width); }
	Property<float, Dirty::Measure> width{0.0f};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		return Size{width > 0.0f ? width.get() : avail.w, 0.0f};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) { backend::Dummy(Vec2{r.w > 0.0f ? r.w : 0.0f, r.h > 0.0f ? r.h : 0.0f}); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 小按钮：与原生 SmallButton 等价，带点击回调
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct SmallButton;

template<FixedString Id, class R, class... Bases>
struct SmallButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(label); }
	Property<std::string, Dirty::Measure> label;
	std::function<void()> onClick;

	Size hint(const Size&) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		return Size{detail::cachedTextSize(label).x + backend::Style().framePadding.x * 2.0f,
		            backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (backend::SmallButton(label) && onClick) onClick();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 水平分隔线（对应原生 Separator）：高度 = 行距
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Rule;

template<FixedString Id, class R, class... Bases>
struct Rule<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		return Size{avail.w, backend::Style().itemSpacing.y};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::Separator(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 将下一段文本基线对齐到带 Frame 的控件；本身不占布局空间。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct AlignTextToFramePadding;

template<FixedString Id, class R, class... Bases>
struct AlignTextToFramePadding<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::AlignTextToFramePadding(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 流式上下文中的强制换行与垂直间隔。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct NewLine;

template<FixedString Id, class R, class... Bases>
struct NewLine<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::NewLine(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Spacing;

template<FixedString Id, class R, class... Bases>
struct Spacing<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::Spacing(); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// BeginGroup/EndGroup：子控件作为一个整体参与 item 查询和流式布局。
template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct Group;

template<FixedString Id, class Child, class R, class... Bases>
struct Group<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Child child;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }
	void draw(const Rect& r) {
		backend::BeginGroup();
		drawWidget(child, r);
		backend::EndGroup();
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: Group child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// PushClipRect/PopClipRect RAII：裁剪子控件绘制与命中测试。
template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct ClipRect;

template<FixedString Id, class Child, class R, class... Bases>
struct ClipRect<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	Child child;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }
	void draw(const Rect& r) {
		// 布局 Rect 是窗口局部坐标；PushClipRect 需要屏幕坐标，用当前光标屏幕位置换算
		const Vec2 origin = backend::GetCursorScreenPos();
		backend::PushClipRect(origin, Vec2{origin.x + r.w, origin.y + r.h}, true);
		drawWidget(child, r);
		backend::PopClipRect();
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: ClipRect child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
