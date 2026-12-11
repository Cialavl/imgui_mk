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

template<FixedString Id>
struct Label {
	static constexpr auto id = Id;

	std::string text;
	// 拉取式文本：每帧取（标题/状态这类随外部状态变化的文本）
	std::function<std::string()> textFn;
	std::optional<ColorSlot> textColor;   // 空 = 默认；否则用该主题色槽（随主题变化）

	Label() = default;
	Label(std::string t) : text(std::move(t)) {}

	Size hint(const Size&) const {
		if (textFn) {
			const std::string shown = textFn();
			const Vec2 s = detail::cachedTextSize(shown);
			return Size{s.x, s.y};
		}
		const Vec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (textFn) text = textFn();
		// 旧实现把 textColor 指向的主题色取出来压到 Text 槽（不是压同名槽），这里保持同样语义：
		// 目标槽固定为 Text，*textColor 只决定取哪个主题色。
		if (textColor) backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(*textColor));
		// 容器给了宽度时按宽度省略，避免长文本被右缘硬切（r.w == 0 为流式上下文，原样输出）
		if (r.w > 0.0f && detail::cachedTextSize(text).x > r.w) {
			const std::string clipped = detail::ellipsize(text, r.w);
			backend::TextUnformatted(clipped);
		}
		else {
			backend::TextUnformatted(text);
		}
		if (textColor) backend::PopStyleColor();
	}
	// 几何缓存签名：静态文案才有意义（textFn 是每帧拉取的动态文本，缓存必然 miss）
	std::uint64_t cacheSignature() const {
		if (textFn) return 0;
		const std::uint64_t colorTag = textColor
			? static_cast<std::uint64_t>(static_cast<int>(*textColor)) + 1ull
			: 0ull;
		return hashText(text) ^ (colorTag * 2654435761ull);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class Click = std::function<void()>>
requires std::invocable<Click&>
struct Button {
	static constexpr auto id = Id;

	std::string label;
	Click onClick{};

	Button() requires std::default_initializable<Click> = default;
	Button(std::string l, Click cb = {})
		: label(std::move(l)), onClick(std::move(cb)) {}

	template<class F>
	requires std::is_assignable_v<Click&, F&&>
	void setOnClick(F&& cb) { onClick = std::forward<F>(cb); }

	Size hint(const Size&) const {
		const Vec2 s = detail::cachedTextSize(label);
		const backend::StyleSnapshot st = backend::Style();
		return Size{
			s.x + st.framePadding.x * 2.0f + st.itemInnerSpacing.x * 2.0f,
			backend::GetFrameHeight()
		};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		// 显式约束的轴（固定尺寸 / 窗口 Fill·Between 跨度）按布局矩形绘制与命中：
		// 一个固定 120×36 的按钮在整个可见矩形内都能点击（含文字右侧留白）；
		// 自然尺寸按钮即使布局给了剩余空间也维持原有绘制/点击尺寸。
		const detail::SizeAuthority authority = detail::drawSizeAuthority();
		const Vec2 size{
			authority.width && r.w > 0.0f ? r.w : 0.0f,
			authority.height && r.h > 0.0f ? r.h : 0.0f};
		if (!backend::Button(label, size)) return;
		if constexpr (requires { onClick == nullptr; }) {
			if (onClick == nullptr) return;
		}
		onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 构造时确定回调：按钮按值持有具体类型，可直接调用捕获 lambda。
template<FixedString Id, class F>
auto makeButton(std::string label, F&& onClick) {
	return Button<Id, std::decay_t<F>>{std::move(label), std::forward<F>(onClick)};
}

template<FixedString Id>
struct TextColored {
	static constexpr auto id = Id;

	std::string text;
	Vec4 color{0.92f, 0.92f, 0.94f, 1.0f};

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
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Separator {
	static constexpr auto id = Id;

	Size hint(const Size&) const {
		return Size{0.0f, backend::GetFrameHeight() + backend::Style().itemSpacing.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::Separator();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id>
struct InvisibleButton {
	static constexpr auto id = Id;
	std::string idname;
	Vec2 size{64.0f, 24.0f};
	ButtonFlags flags = 0;
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{size.x, size.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (backend::InvisibleButton(cid, size, flags) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ArrowButton {
	static constexpr auto id = Id;
	std::string idname;
	Dir direction = Dir::Right;
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{backend::GetFrameHeight(), backend::GetFrameHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (backend::ArrowButton(cid, direction) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextLink {
	static constexpr auto id = Id;
	std::string label;
	std::function<void()> onClick;

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { if (backend::TextLink(label) && onClick) onClick(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextLinkOpenURL {
	static constexpr auto id = Id;
	std::string label;
	std::string url;             // 空 = 以 label 作为 URL

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::TextLinkOpenURL(label, url); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextDisabled {
	static constexpr auto id = Id;
	std::string text;

	Size hint(const Size&) const { const Vec2 s = detail::cachedTextSize(text); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::TextDisabled(text); }
	std::uint64_t cacheSignature() const { return hashText(text); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Bullet {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{backend::GetTreeNodeToLabelSpacing(), backend::GetTextLineHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::Bullet(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 裸绘制桥：把普通 callable 包装成静态控件（可再被 AnyWidget::own 包装）
template<FixedString Id, class F>
struct FnWidget {
	static constexpr auto id = Id;

	F fn;

	FnWidget() = default;
	FnWidget(F f) : fn(std::move(f)) {}

	// 裸绘制默认占一行高：hint 为 0 时容器会给 0 高度，绘制内容会盖到下一个控件上
	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{Policy::Expanding, Policy::Preferred}; }

	void draw(const Rect& r) {
		backend::SetCursorPos(Vec2{r.x, r.y});
		fn();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 弹性空白：HBox 里推挤后续控件到右端；width>0 时固定宽
template<FixedString Id>
struct Spacer {
	static constexpr auto id = Id;
	float width = 0.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{width > 0.0f ? width : avail.w, 0.0f};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) { backend::Dummy(Vec2{r.w > 0.0f ? r.w : 0.0f, r.h > 0.0f ? r.h : 0.0f}); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 小按钮：与原生 SmallButton 等价，带点击回调
template<FixedString Id>
struct SmallButton {
	static constexpr auto id = Id;
	std::string label;
	std::function<void()> onClick;

	Size hint(const Size&) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{detail::cachedTextSize(label).x + backend::Style().framePadding.x * 2.0f,
		            backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (backend::SmallButton(label) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 水平分隔线（对应原生 Separator）：高度 = 行距
template<FixedString Id>
struct Rule {
	static constexpr auto id = Id;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{avail.w, backend::Style().itemSpacing.y};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { backend::Separator(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 将下一段文本基线对齐到带 Frame 的控件；本身不占布局空间。
template<FixedString Id>
struct AlignTextToFramePadding {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::AlignTextToFramePadding(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 流式上下文中的强制换行与垂直间隔。
template<FixedString Id>
struct NewLine {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::NewLine(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Spacing {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { backend::Spacing(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// BeginGroup/EndGroup：子控件作为一个整体参与 item 查询和流式布局。
template<FixedString Id, class Child>
struct Group {
	static constexpr auto id = Id;
	Child child;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }
	void draw(const Rect& r) {
		backend::BeginGroup();
		drawWidget(child, r);
		backend::EndGroup();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: Group child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// PushClipRect/PopClipRect RAII：裁剪子控件绘制与命中测试。
template<FixedString Id, class Child>
struct ClipRect {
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

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: ClipRect child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
