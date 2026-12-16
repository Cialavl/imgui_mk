export module mkui:controls_display;
import std;
import :types;
import :backend;
import :style;
import :widget;

// Mk::wg2 显示类控件分区：显示原子控件、静态装饰件、图表、轻量富文本与图标。
//
// 由 imgui_mk/include/imgui_mk/ui/wg2/widgets/ 下的 display.h / decorator.h /
// chart.h / richtext.h / icon.h 合并迁移：公开 API 的类型名、成员名、模板参数、
// 函数名与语义保持不变，只把原生类型换成框架类型、原生调用改走 backend:: 入口。

// ============ 原生补齐：列表级图片绘制（不导出，导出模板实例化时仍可解析） ============

namespace Mk::wg2::detail {
// Image 控件沿用旧实现：直接在窗口绘制列表上贴图（不提交 item，支持 keepAspect
// 子矩形与自定义圆角/边框）；后端接口没有对应的列表级画图入口，这里补一个只收
// 框架类型的最小操作，实现在 src/controls_display_local.cpp。
void displayDrawImage(backend::NativeDrawList list, TextureHandle texture, Vec2 a, Vec2 b,
	Vec2 uv0, Vec2 uv1, Color32 tint, float rounding);
} // namespace Mk::wg2::detail

export namespace Mk::wg2 {

// ============ 显示类原子控件（display.h） ============

// Mk::wg2 显示类原子控件：直接 template struct。

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ProgressBar;

template<FixedString Id, class R, class... Bases>
struct ProgressBar<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(fraction, fractionFn, overlay, value); }
	float currentValue() const {
		if constexpr (std::convertible_to<R, float>) {
			if (auto* source = this->resource()) return static_cast<float>(*source);
		}
		return fractionFn ? fractionFn() : (fraction ? *fraction : value.get());
	}
	Property<float*, Dirty::Paint> fraction{nullptr};
	// 拉取式比例：设置后每帧调用（动画/派生值无需外部变量）
	Property<std::function<float()>, Dirty::Paint> fractionFn;
	Property<std::string, Dirty::Paint> overlay;
	Property<float, Dirty::Paint> value;
	bool stableHint() const { return true; }

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 200.0f, backend::GetFrameHeight()};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const float f = currentValue();
		backend::ProgressBar(f, Vec2(r.w, r.h), overlay);
	}
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct TextWrapped;

template<FixedString Id, class R, class... Bases>
struct TextWrapped<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(text); }
	Property<std::string, Dirty::Measure> text;

	Size hint(const Size& avail) const {
		const Vec2 s = detail::cachedTextSize(text, true, avail.w);
		return Size{avail.w, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		backend::PushTextWrapPos(backend::GetCursorPos().x + r.w);
		backend::TextUnformatted(text);
		backend::PopTextWrapPos();
	}
	std::uint64_t cacheSignature() const { return hashText(text); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct BulletText;

template<FixedString Id, class R, class... Bases>
struct BulletText<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(text); }
	Property<std::string, Dirty::Measure> text;

	Size hint(const Size&) const {
		const Vec2 s = detail::cachedTextSize(text);
		return Size{s.x + 16.0f, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::BulletText(text);
	}
	std::uint64_t cacheSignature() const { return hashText(text); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct LabelText;

template<FixedString Id, class R, class... Bases>
struct LabelText<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, value, valueFn); }
	Property<std::string, Dirty::Measure> name;
	Property<std::string, Dirty::Measure> value;
	Property<std::function<std::string()>, Dirty::Measure> valueFn;

	template<class F>
	void setValueFn(F&& fn) { valueFn = std::forward<F>(fn); }
	detail::TextSnapshot snapshot;

	Size hint(const Size&) const {
		const float nameW = detail::cachedTextSize(name).x;
		const Vec2 v = detail::cachedTextSize(snapshot.read(value.get(), valueFn.get()));
		return Size{v.x + nameW + 8.0f, v.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::TextUnformatted(snapshot.read(value.get(), valueFn.get()));
		backend::SameLine(0.0f, 8.0f);
		backend::TextDisabled(name);
	}
	std::uint64_t cacheSignature() const {
		if (valueFn) return 0;   // 动态值：缓存必然 miss
		return hashText(name) * 31ull ^ hashText(value);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Selectable;

template<FixedString Id, class R, class... Bases>
struct Selectable<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, selected, flags); }
	Property<std::string, Dirty::Measure> name;
	Property<bool*, Dirty::Paint> selected{nullptr};
	Property<SelectableFlags, Dirty::Paint> flags{0};
	std::function<void()> onClick;

	Size hint(const Size& avail) const {
		const float h = detail::cachedTextSize(name).y + backend::Style().framePadding.y * 2.0f;
		return Size{avail.w > 0.0f ? avail.w : 160.0f, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 sp = backend::Style().itemSpacing;
		const Vec2 cp = backend::GetCursorPos();
		backend::SetCursorPos(Vec2(
			cp.x + std::trunc(sp.x * 0.5f),
			cp.y + std::trunc(sp.y * 0.5f)));
		// 旧实现传 bool* 选中态：原生在返回 true 时把选中态取反；这里用值重载 + 手动取反保持语义
		if (backend::Selectable(name, selected ? *selected : false, flags, Vec2(std::max(0.f, r.w - sp.x), std::max(0.f, r.h - sp.y)))) {
			if (selected) *selected = !*selected;
			if (onClick) onClick();
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct SeparatorText;

template<FixedString Id, class R, class... Bases>
struct SeparatorText<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name); }
	Property<std::string, Dirty::Measure> name;

	Size hint(const Size&) const {
		return Size{0.0f, backend::GetFrameHeight() + backend::Style().itemSpacing.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		backend::SeparatorText(name);
	}
	std::uint64_t cacheSignature() const { return hashText(name); }
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 等比放进盒子的矩形（居中）
struct FitRect { float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f; };
inline FitRect fitRect(float srcW, float srcH, float boxW, float boxH) {
	FitRect r{0.0f, 0.0f, boxW, boxH};
	if (srcW <= 0.0f || srcH <= 0.0f || boxW <= 0.0f || boxH <= 0.0f) return r;
	const float scale = std::min(boxW / srcW, boxH / srcH);
	r.w = srcW * scale;
	r.h = srcH * scale;
	r.x = (boxW - r.w) * 0.5f;
	r.y = (boxH - r.h) * 0.5f;
	return r;
}

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Image;

template<FixedString Id, class R, class... Bases>
struct Image<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(tex, size, srcSize, keepAspect, rounding, border, borderColor, tint, uv0, uv1);
	}
	Property<TextureHandle, Dirty::Paint> tex;
	Property<Vec2, Dirty::Measure> size{Vec2{64.0f, 64.0f}};
	Property<Vec2, Dirty::Measure> srcSize{Vec2{0.0f, 0.0f}};   // 原图尺寸（keepAspect 时用）
	Property<bool, Dirty::Measure> keepAspect{false};   // 在布局矩形内等比缩放（居中）
	Property<float, Dirty::Paint> rounding{0.0f};   // 圆角
	Property<float, Dirty::Paint> border{0.0f};   // 边框粗细
	Property<Color32, Dirty::Paint> borderColor{0};   // 0 = 主题边框色
	Property<Color32, Dirty::Paint> tint{0};   // 0 = 原色
	Property<Vec2, Dirty::Paint> uv0{Vec2{0.0f, 0.0f}};
	Property<Vec2, Dirty::Paint> uv1{Vec2{1.0f, 1.0f}};

	Size hint(const Size&) const { return Size{size.get().x, size.get().y}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const auto authority = detail::drawSizeAuthority();
		const float w = authority.width || (keepAspect && r.w > 0) ? r.w : size.get().x;
		const float h = authority.height || (keepAspect && r.h > 0) ? r.h : size.get().y;
		if (!(w > 0 && h > 0)) { backend::Dummy({}); return; }

		Vec2 o(0.0f, 0.0f);
		Vec2 e(w, h);
		if (keepAspect && srcSize.get().x > 0.0f && srcSize.get().y > 0.0f) {
			const FitRect fit = fitRect(srcSize.get().x, srcSize.get().y, w, h);
			o = Vec2(fit.x, fit.y);
			e = Vec2(fit.x + fit.w, fit.y + fit.h);
		}

		backend::SetCursorPos(Vec2(r.x, r.y));
		const Vec2 sp = backend::GetCursorScreenPos();
		backend::Dummy({w, h});  // 注册整块布局区域，避免沿用前一个控件的交互状态。
		const Vec2 a(sp.x + o.x, sp.y + o.y);
		const Vec2 b(sp.x + e.x, sp.y + e.y);
		const backend::NativeDrawList dl = backend::WindowDrawList();
		const TextureHandle t = textureOr(tex);   // 未设纹理 → 引擎默认棋盘
		const Color32 col = tint ? tint.get() : Color32{0xFFFFFFFFu};   // 0xFFFFFFFF = 不透明白
		detail::displayDrawImage(dl, t, a, b, uv0, uv1, col, rounding);
		if (border > 0.0f) {
			backend::DrawRect(dl, a, b,
				borderColor ? borderColor.get() : backend::GetStyleColorU32(ColorSlot::Border),
				rounding, border);   // 1.92：AddRect 参数序改为 (rounding, thickness, flags)
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ImageButton;

template<FixedString Id, class R, class... Bases>
struct ImageButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(tex, size, uv0, uv1, background, tint); }
	Property<TextureHandle, Dirty::Paint> tex;
	Property<Vec2, Dirty::Measure> size{Vec2{64.0f, 64.0f}};
	Property<Vec2, Dirty::Paint> uv0{Vec2{0.0f, 0.0f}};
	Property<Vec2, Dirty::Paint> uv1{Vec2{1.0f, 1.0f}};
	Property<Vec4, Dirty::Paint> background{Vec4{0.0f, 0.0f, 0.0f, 0.0f}};
	Property<Vec4, Dirty::Paint> tint{Vec4{1.0f, 1.0f, 1.0f, 1.0f}};
	std::function<void()> onClick;

	template<class F>
	void setOnClick(F&& cb) { onClick = std::forward<F>(cb); }

	Size hint(const Size&) const { return Size{size.get().x, size.get().y}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (backend::ImageButton("wg2_imagebtn", textureOr(tex), size, uv0, uv1, background, tint) && onClick) onClick();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct PlotLines;

template<FixedString Id, class R, class... Bases>
struct PlotLines<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(name, values, valuesFn, size, valuesOffset, overlayText, scaleMin, scaleMax, stride);
	}
	Property<std::string, Dirty::Paint> name;
	Property<const std::vector<float>*, Dirty::Paint> values{nullptr};
	// 拉取式数据：设置后每帧取一次（自行生成曲线，避免外部维护缓冲）
	Property<std::function<const std::vector<float>&()>, Dirty::Paint> valuesFn;
	Property<Vec2, Dirty::Measure> size{Vec2{0.0f, 60.0f}};
	Property<int, Dirty::Paint> valuesOffset{0};
	Property<std::string, Dirty::Paint> overlayText;
	Property<float, Dirty::Paint> scaleMin{std::numeric_limits<float>::max()};
	Property<float, Dirty::Paint> scaleMax{std::numeric_limits<float>::max()};
	Property<int, Dirty::Paint> stride{sizeof(float)};

	const std::vector<float>* data() const { return valuesFn ? &valuesFn() : values; }

	Size hint(const Size& avail) const {
		return Size{size.get().x > 0.0f ? size.get().x : avail.w, size.get().y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const std::vector<float>* values = data();
		if (!values || values->empty()) return;
		backend::PlotLines(name, values->data(), static_cast<int>(values->size()),
			valuesOffset, overlayText, scaleMin, scaleMax,
			Vec2(detail::frameWidthFor(r.w, name), r.h), stride);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct PlotHistogram;

template<FixedString Id, class R, class... Bases>
struct PlotHistogram<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) {
		link(name, values, valuesFn, size, valuesOffset, overlayText, scaleMin, scaleMax, stride);
	}
	Property<std::string, Dirty::Paint> name;
	Property<const std::vector<float>*, Dirty::Paint> values{nullptr};
	Property<std::function<const std::vector<float>&()>, Dirty::Paint> valuesFn;
	Property<Vec2, Dirty::Measure> size{Vec2{0.0f, 60.0f}};
	Property<int, Dirty::Paint> valuesOffset{0};
	Property<std::string, Dirty::Paint> overlayText;
	Property<float, Dirty::Paint> scaleMin{std::numeric_limits<float>::max()};
	Property<float, Dirty::Paint> scaleMax{std::numeric_limits<float>::max()};
	Property<int, Dirty::Paint> stride{sizeof(float)};

	const std::vector<float>* data() const { return valuesFn ? &valuesFn() : values; }
	Size hint(const Size& avail) const { return Size{size.get().x > 0.0f ? size.get().x : avail.w, size.get().y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const std::vector<float>* values = data();
		if (!values || values->empty()) return;
		backend::PlotHistogram(name, values->data(), static_cast<int>(values->size()),
			valuesOffset, overlayText, scaleMin, scaleMax,
			Vec2(detail::frameWidthFor(r.w, name), r.h), stride);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class T, class R = void, class = detail::ResourceBases<R>>
requires (std::same_as<T, bool> || std::same_as<T, std::int32_t>
	|| std::same_as<T, std::uint32_t> || std::same_as<T, float>)
struct Value;

template<FixedString Id, class T, class R, class... Bases>
struct Value<Id, T, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(prefix, value, floatFormat); }
	Property<std::string, Dirty::Measure> prefix;
	Property<T, Dirty::Paint> value;
	Property<std::string, Dirty::Paint> floatFormat;

	Size hint(const Size&) const { return Size{detail::cachedTextSize(prefix).x + 64.0f, backend::GetTextLineHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		// 旧实现走原生 Value 帮助函数：按 "%s: <值>" 生成文本后提交。Text 与
		// TextUnformatted 走同一条 TextEx 渲染路径，这里按相同格式串生成文本，输出与布局一致。
		char buf[512]{};
		if constexpr (std::floating_point<T>) {
			const auto* fmt = backend::NumericFormat(ScalarDataType::Double, floatFormat.c_str());
			std::snprintf(buf, sizeof(buf), fmt && *fmt ? fmt : "%.3f", static_cast<double>(value.get()));
			backend::TextUnformatted(std::format("{}: {}", prefix.get(), buf));
			return;
		}
		else if constexpr (std::same_as<T, bool>) {
			std::snprintf(buf, sizeof(buf), "%s: %s", prefix.c_str(), value ? "true" : "false");
		}
		else {
			// 原 Value(unsigned int) 内部也用 "%d" 输出，保持同样的数值文本
			std::snprintf(buf, sizeof(buf), "%s: %d", prefix.c_str(), static_cast<int>(value));
		}
		backend::TextUnformatted(std::string_view(buf));
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct EllipsisLabel;

template<FixedString Id, class R, class... Bases>
struct EllipsisLabel<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(text, valueFn); }
	Property<std::string, Dirty::Measure> text;
	Property<std::function<std::string()>, Dirty::Measure> valueFn;

	template<class F>
	void setValueFn(F&& fn) { valueFn = std::forward<F>(fn); }
	detail::TextSnapshot snapshot;

	Size hint(const Size& avail) const {
		const Vec2 s = detail::cachedTextSize(snapshot.read(text.get(), valueFn.get()));
		return Size{avail.w > 0.0f ? avail.w : s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const auto shown = snapshot.read(text.get(), valueFn.get());
		if (detail::cachedTextSize(shown).x <= r.w) {
			backend::TextUnformatted(shown);
			return;
		}
		const std::string clipped = detail::ellipsize(shown, std::max(r.w, 0.0f));
		backend::TextUnformatted(clipped);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 静态装饰件（decorator.h） ============

// Mk::wg2 静态装饰件：包装一个编译期子控件，不再使用运行时 node.add。

template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct ItemWidth;

template<FixedString Id, class Child, class R, class... Bases>
struct ItemWidth<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Child child;
	void bindProperties(detail::PropertyLink link) { link(width); }
	Property<float, Dirty::Measure> width{0.0f};

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		// 用子项自身宽度作为绘制矩形：drawWidget 会按 r.w 设置 SetNextItemWidth，
		// 否则外层容器的整行宽度会覆盖这里的限宽意图（PushItemWidth 被 next-item 宽度覆盖）
		const float w = width > 0.0f ? width.get() : r.w;
		drawWidget(child, Rect{r.x, r.y, w, r.h});
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: decorator child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct Indent;

template<FixedString Id, class Child, class R, class... Bases>
struct Indent<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Child child;
	void bindProperties(detail::PropertyLink link) { link(amount); }
	Property<float, Dirty::Measure> amount{0.0f};

	Size hint(const Size& avail) const {
		const Size s = hintOf(child, Size{std::max(0.0f, avail.w - amount), avail.h});
		return Size{s.w + amount, s.h};
	}

	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		const Rect inner{r.x + amount, r.y, std::max(0.0f, r.w - amount), r.h};
		backend::Indent(amount);
		drawWidget(child, inner);
		backend::Unindent(amount);
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: decorator child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 偏移装饰器：整体平移子控件（em 单位随字号缩放），用于 Overlay 叠放时错开元素，
// 避免两个子控件文字完全叠在一起。
template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct Offset;

template<FixedString Id, class Child, class R, class... Bases>
struct Offset<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Child child;
	void bindProperties(detail::PropertyLink link) { link(dxEm, dyEm, dx, dy); }
	Property<float, Dirty::Measure> dxEm{0.0f};
	Property<float, Dirty::Measure> dyEm{0.0f};   // 以当前字号为单位
	Property<float, Dirty::Measure> dx{0.0f};
	Property<float, Dirty::Measure> dy{0.0f};   // 额外像素

	Size hint(const Size& avail) const {
		const float ox = dxEm * backend::GetFontSize() + dx;
		const float oy = dyEm * backend::GetFontSize() + dy;
		const Size s = hintOf(child, Size{std::max(0.0f, avail.w - ox), std::max(0.0f, avail.h - oy)});
		return Size{s.w + std::max(0.0f, ox), s.h + std::max(0.0f, oy)};
	}

	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		const float ox = dxEm * backend::GetFontSize() + dx;
		const float oy = dyEm * backend::GetFontSize() + dy;
		drawWidget(child, Rect{r.x + ox, r.y + oy,
			std::max(1.0f, r.w - ox), std::max(1.0f, r.h - oy)});
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: decorator child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct Colored;

template<FixedString Id, class Child, class R, class... Bases>
struct Colored<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Child child;
	void bindProperties(detail::PropertyLink link) { link(color); }
	Property<Vec4, Dirty::Paint> color{Vec4{1.0f, 1.0f, 1.0f, 1.0f}};

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		backend::PushStyleColor(ColorSlot::Text, color);
		drawWidget(child, r);
		backend::PopStyleColor();
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: decorator child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct Tooltip;

template<FixedString Id, class Child, class R, class... Bases>
struct Tooltip<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	Child child;
	void bindProperties(detail::PropertyLink link) { link(text); }
	Property<std::string, Dirty::Paint> text;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		drawWidget(child, r);
		if (!text.empty() && backend::IsItemHovered()) {
			backend::SetTooltip(text);
		}
	}

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: decorator child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 图表（chart.h） ============

// Mk::wg2 图表：折线 / 柱状（draw list 自绘，无第三方依赖）

namespace detail {
// 数值 → 像素（y 轴翻转，超出范围钳制；lo==hi 落在中间）
inline float mapValue(float v, float lo, float hi, float yBottom, float yTop) {
	if (hi <= lo) return (yBottom + yTop) * 0.5f;
	const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
	return yBottom + (yTop - yBottom) * t;
}
} // namespace detail

struct ChartSeries {
	bool operator==(const ChartSeries&) const = default;
	std::vector<float> values;
	Color32 color = 0;          // 0 = 主题 PlotLines 色
	std::string name;
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct LineChart;

template<FixedString Id, class R, class... Bases>
struct LineChart<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(series, grid, idname); }
	Property<std::vector<ChartSeries>, Dirty::Paint> series;
	Property<bool, Dirty::Paint> grid{true};
	Property<std::string, Dirty::Paint> idname;
private:
	std::vector<Vec2> lineVertices;   // 折线顶点复用缓冲：避免每帧分配
public:

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 320.0f, avail.h > 0.0f ? avail.h : 160.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (r.w <= 16.0f || r.h <= 16.0f) return;
		backend::SetCursorPos(Vec2(r.x, r.y));
		const Vec2 o = backend::GetCursorScreenPos();
		const backend::NativeDrawList dl = backend::WindowDrawList();
		const Vec2 a(o.x + 36.0f, o.y + 8.0f);
		const Vec2 b(o.x + r.w - 8.0f, o.y + r.h - 8.0f);

		float lo = 0.0f;
		float hi = 1.0f;
		bool any = false;
		for (const auto& s : series) {
			for (float v : s.values) {
				if (!any) { lo = hi = v; any = true; }
				else { lo = std::min(lo, v); hi = std::max(hi, v); }
			}
		}
		if (!any) { lo = 0.0f; hi = 1.0f; }
		if (hi <= lo) hi = lo + 1.0f;

		if (grid) {
			const Color32 g = backend::GetStyleColorU32(ColorSlot::Separator);
			for (int i = 0; i <= 4; ++i) {
				const float y = a.y + (b.y - a.y) * static_cast<float>(i) / 4.0f;
				backend::DrawLine(dl, Vec2(a.x, y), Vec2(b.x, y), g);
			}
		}
		const Color32 axis = backend::GetStyleColorU32(ColorSlot::TextDisabled);
		backend::DrawLine(dl, Vec2(a.x, a.y), Vec2(a.x, b.y), axis);
		backend::DrawLine(dl, Vec2(a.x, b.y), Vec2(b.x, b.y), axis);

		for (const auto& s : series) {
			if (s.values.size() < 2) continue;
			const Color32 col = s.color ? s.color : backend::GetStyleColorU32(ColorSlot::PlotLines);
			// 一条折线一次提交（旧实现每两点一次 AddLine）；大点集按像素列降采样，只保留每列 min/max 峰值
			buildPolyline(s, a, b, lo, hi);
			if (lineVertices.size() >= 2) {
				// 沿路径一次成线：与旧实现的一次 AddPolyline 等价（1.92 起参数序为 col/thickness/flags）
				backend::DrawPathClear(dl);
				for (const Vec2& p : lineVertices) backend::DrawPathLineTo(dl, p);
				backend::DrawPathStroke(dl, col, false, 1.5f);
			}
		}

		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.2f", hi);
		backend::DrawText(dl, Vec2(o.x + 2.0f, a.y - 6.0f), buf, axis, 0.0f);
		std::snprintf(buf, sizeof(buf), "%.2f", lo);
		backend::DrawText(dl, Vec2(o.x + 2.0f, b.y - 6.0f), buf, axis, 0.0f);
	}

	// 折线顶点：小点集逐点原样（与旧实现几何等价），大点集按像素列降采样（每列保留 min/max）
	void buildPolyline(const ChartSeries& s, const Vec2& a, const Vec2& b, float lo, float hi) {
		lineVertices.clear();
		const int count = static_cast<int>(s.values.size());
		const float spanX = b.x - a.x;
		const float denom = static_cast<float>(count - 1);
		auto point = [&](int i) {
			return Vec2(a.x + spanX * static_cast<float>(i) / denom,
				detail::mapValue(s.values[static_cast<std::size_t>(i)], lo, hi, b.y, a.y));
		};
		const int columns = static_cast<int>(spanX);
		if (columns <= 0 || count <= columns * 2) {   // 每像素列不足 2 点：直接逐点连线
			lineVertices.reserve(static_cast<std::size_t>(count));
			for (int i = 0; i < count; ++i) lineVertices.push_back(point(i));
			return;
		}
		lineVertices.reserve(static_cast<std::size_t>(columns) * 2 + 2);
		lineVertices.push_back(point(0));
		for (int c = 0; c < columns; ++c) {
			const int begin = static_cast<int>(static_cast<long long>(c) * count / columns);
			const int end = static_cast<int>(static_cast<long long>(c + 1) * count / columns);
			if (begin >= end) continue;
			int iMin = begin, iMax = begin;
			for (int i = begin + 1; i < end; ++i) {
				const float v = s.values[static_cast<std::size_t>(i)];
				if (v < s.values[static_cast<std::size_t>(iMin)]) iMin = i;
				if (v > s.values[static_cast<std::size_t>(iMax)]) iMax = i;
			}
			// x 必须单调不减：同一列里按下标顺序输出 min/max
			if (iMin == iMax) {
				lineVertices.push_back(point(iMin));
			} else if (iMin < iMax) {
				lineVertices.push_back(point(iMin));
				lineVertices.push_back(point(iMax));
			} else {
				lineVertices.push_back(point(iMax));
				lineVertices.push_back(point(iMin));
			}
		}
		lineVertices.push_back(point(count - 1));
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct BarChart;

template<FixedString Id, class R, class... Bases>
struct BarChart<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(values, color, gap, idname); }
	Property<std::vector<float>, Dirty::Paint> values;
	Property<Color32, Dirty::Paint> color{0};   // 0 = 主题 PlotHistogram 色
	Property<float, Dirty::Paint> gap{2.0f};
	Property<std::string, Dirty::Paint> idname;

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 320.0f, avail.h > 0.0f ? avail.h : 140.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (r.w <= 16.0f || r.h <= 16.0f || values.empty()) return;
		backend::SetCursorPos(Vec2(r.x, r.y));
		const Vec2 o = backend::GetCursorScreenPos();
		const backend::NativeDrawList dl = backend::WindowDrawList();
		const Vec2 a(o.x + 36.0f, o.y + 8.0f);
		const Vec2 b(o.x + r.w - 8.0f, o.y + r.h - 8.0f);

		float lo = 0.0f;
		float hi = 0.0f;
		for (float v : values) { lo = std::min(lo, v); hi = std::max(hi, v); }
		if (hi <= lo) hi = lo + 1.0f;

		const Color32 col = color ? color.get() : backend::GetStyleColorU32(ColorSlot::PlotHistogram);
		const float step = (b.x - a.x) / static_cast<float>(values.size());
		const float barW = std::max(1.0f, step - gap);
		const float zeroY = detail::mapValue(0.0f, lo, hi, b.y, a.y);
		for (std::size_t i = 0; i < values.size(); ++i) {
			const float x = a.x + step * static_cast<float>(i);
			const float y = detail::mapValue(values[i], lo, hi, b.y, a.y);
			const float top = std::min(y, zeroY);
			const float bottom = std::max(y, zeroY);
			backend::DrawRectFilled(dl, Vec2(x, top), Vec2(x + barW, bottom), col);
		}
		backend::DrawLine(dl, Vec2(a.x, zeroY), Vec2(b.x, zeroY), backend::GetStyleColorU32(ColorSlot::TextDisabled));
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 轻量富文本（richtext.h） ============

// Mk::wg2 轻量富文本：**加粗**、代码（反引号包裹）、[链接](href)
//   没有粗体字库，加粗用强调色呈现；代码用等宽字体；链接可点击。

enum class RichKind { Text, Bold, Code, Link };

struct RichSpan {
	RichKind kind = RichKind::Text;
	std::string text;
	std::string href;
};

// 解析轻量标记；未闭合的标记按普通文本处理
inline std::vector<RichSpan> parseRichText(const std::string& src) {
	constexpr char kTick = 96;   // 反引号
	std::vector<RichSpan> out;
	std::string plain;
	auto flush = [&] {
		if (!plain.empty()) {
			out.push_back(RichSpan{RichKind::Text, plain, {}});
			plain.clear();
		}
	};

	for (std::size_t i = 0; i < src.size();) {
		if (i + 1 < src.size() && src[i] == '*' && src[i + 1] == '*') {
			const std::size_t end = src.find("**", i + 2);
			if (end != std::string::npos) {
				flush();
				out.push_back(RichSpan{RichKind::Bold, src.substr(i + 2, end - i - 2), {}});
				i = end + 2;
				continue;
			}
		}
		if (src[i] == kTick) {
			const std::size_t end = src.find(kTick, i + 1);
			if (end != std::string::npos) {
				flush();
				out.push_back(RichSpan{RichKind::Code, src.substr(i + 1, end - i - 1), {}});
				i = end + 1;
				continue;
			}
		}
		if (src[i] == '[') {
			const std::size_t mid = src.find("](", i + 1);
			const std::size_t end = (mid == std::string::npos) ? std::string::npos : src.find(')', mid + 2);
			if (mid != std::string::npos && end != std::string::npos) {
				flush();
				out.push_back(RichSpan{RichKind::Link, src.substr(i + 1, mid - i - 1), src.substr(mid + 2, end - mid - 2)});
				i = end + 1;
				continue;
			}
		}
		plain += src[i++];
	}
	flush();
	return out;
}

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct RichText;

template<FixedString Id, class R, class... Bases>
struct RichText<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(text); }
	Property<std::string, Dirty::Measure> text;
	std::function<void(const std::string&)> onLink;
private:
	// 解析缓存：text 不变时不再每帧 parseRichText（hint 与 draw 共用同一份结果）
	mutable std::string cachedText;
	mutable std::vector<RichSpan> cachedSpans;

public:
	const std::vector<RichSpan>& parsed() const {
		if (cachedText != text.get()) {
			cachedText = text.get();
			cachedSpans = parseRichText(text);
		}
		return cachedSpans;
	}

	Size hint(const Size& avail) const {
		// 用缓存算宽度与行数：多行文本不再恒定报一行高
		const std::vector<RichSpan>& spans = parsed();
		float w = 0.0f;
		int lines = 1;
		for (const RichSpan& s : spans) {
			w += detail::cachedTextSize(s.text).x;
			for (const char ch : s.text) {
				if (ch == '\n') ++lines;
			}
		}
		const float h = backend::GetTextLineHeightWithSpacing() * static_cast<float>(lines);
		return Size{avail.w > 0.0f ? avail.w : std::max(w, 320.0f), h};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		const std::vector<RichSpan>& spans = parsed();
		bool first = true;
		for (const auto& s : spans) {
			if (!first) backend::SameLine(0.0f, 0.0f);
			first = false;
			switch (s.kind) {
			case RichKind::Bold:
				backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(ColorSlot::CheckMark));
				backend::TextUnformatted(s.text);
				backend::PopStyleColor();
				break;
			case RichKind::Code: {
				FontScope scope(monoFont());
				backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(ColorSlot::TextDisabled));
				backend::TextUnformatted(s.text);
				backend::PopStyleColor();
				break;
			}
			case RichKind::Link: {
				backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(ColorSlot::CheckMark));
				backend::TextUnformatted(s.text);
				backend::PopStyleColor();
				// 后端没有 GetItemRectMin/Max 入口，用 item 快照（同一次原生调用）取本行矩形
				const backend::ItemSnapshot item = backend::ItemStateSnapshot();
				backend::DrawLine(backend::WindowDrawList(),
					Vec2(item.rectMin.x, item.rectMax.y), Vec2(item.rectMax.x, item.rectMax.y),
					backend::GetStyleColorU32(ColorSlot::CheckMark));
				if (backend::IsItemClicked() && onLink) onLink(s.href);
				break;
			}
			case RichKind::Text:
			default:
				backend::TextUnformatted(s.text);
				break;
			}
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 图标（icon.h） ============

// Mk::wg2 图标：图标字体注册 + 码点转 UTF-8 + 图标控件
//   用法：setIconFont(fontHandle);   // 字体由 style 分区加载后传入句柄
//         IconText<Id("icon")>{ .glyph = 0xF001 };

namespace detail {
inline FontHandle& iconFontSlot() {
	static FontHandle font{};
	return font;
}
} // namespace detail

inline void setIconFont(FontHandle font) { detail::iconFontSlot() = font; }
inline FontHandle iconFont() { return detail::iconFontSlot(); }

// Unicode 码点 → UTF-8（图标字体通常用私有区码点）
inline std::string iconGlyph(unsigned int cp) {
	std::string s;
	if (cp < 0x80u) {
		s += static_cast<char>(cp);
	}
	else if (cp < 0x800u) {
		s += static_cast<char>(0xC0u | (cp >> 6));
		s += static_cast<char>(0x80u | (cp & 0x3Fu));
	}
	else if (cp < 0x10000u) {
		s += static_cast<char>(0xE0u | (cp >> 12));
		s += static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
		s += static_cast<char>(0x80u | (cp & 0x3Fu));
	}
	else {
		s += static_cast<char>(0xF0u | (cp >> 18));
		s += static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
		s += static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
		s += static_cast<char>(0x80u | (cp & 0x3Fu));
	}
	return s;
}

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct IconText;

template<FixedString Id, class R, class... Bases>
struct IconText<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(glyph, color); }
	Property<unsigned int, Dirty::Measure> glyph{0};
	Property<Color32, Dirty::Paint> color{0};   // 0 = 主题文字色

	Size hint(const Size&) const { return Size{backend::GetFrameHeight(), backend::GetFrameHeight()}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		FontScope scope(iconFont());
		// Color32 重载与旧 PushStyleColor(slot, 原生 U32) 等价（不做样式 alpha 叠乘）
		if (color) backend::PushStyleColor(ColorSlot::Text, color);
		backend::TextUnformatted(iconGlyph(glyph));
		if (color) backend::PopStyleColor();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
