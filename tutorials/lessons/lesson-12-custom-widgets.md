# 第 12 课：扩展你自己的 wg2 控件

配套程序：`modules/lesson12.cppm` + `src/tutorial12_custom.cpp`，构建目标 `tutorial12`。
wg2 自定义控件就是满足 `StaticWidget` concept 的普通 struct——不继承、不注册、不写工厂。

## 12.1 控件协议

一个控件必须提供：

```cpp
static constexpr auto id = Id;          // 编译期身份；Id 是外层模板参数 FixedString Id
ChromeSlot chromeSlot{};                 // 状态槽：进树控件必须持有
Size hint(const Size& avail) const;      // 期望尺寸（可读 avail）
Policy policy() const;                   // 伸缩策略
void draw(const Rect& r);                // 在给定矩形里绘制/交互
```

少了 `chromeSlot` 时 `StaticWidget` concept 不成立，编译期就直接报错——
这是新协议的准入条件，也是"控件状态随对象生命周期"的载体。

一个组合式自定义控件（内部还是框架控件）：

```cpp
template<FixedString WId>
struct BadgeRow {
    static constexpr auto id = WId;      // 模板参数别叫 Id，避免遮蔽全局 Id("...")

    ChromeSlot chromeSlot{};
    Label<Id("badge")> badge;
    Label<Id("text")> text;
    float gap = 8.0f;

    Size hint(const Size&) const {
        const Size b = badge.hint(Size{0.0f, 0.0f});
        const Size t = text.hint(Size{0.0f, 0.0f});
        return Size{b.w + gap + t.w, std::max(b.h, t.h)};
    }

    Policy policy() const { return Policy{}; }

    void draw(const Rect& r) {
        const Size b = badge.hint(Size{0.0f, 0.0f});
        drawWidget(badge, Rect{r.x, r.y, b.w, r.h});
        drawWidget(text, Rect{r.x + b.w + gap, r.y, r.w - b.w - gap, r.h});
    }
};
```

如果是"纯自绘"控件（不提交框架控件），`draw()` 里一律走
`Mk::wg2::backend::` 或 `Canvas::window()`，不要出现 `ImGui::`：

```cpp
void draw(const Rect& r) {
    Canvas canvas = Canvas::window();
    canvas.rectFilled(r, color(ColorSlot::Button), 4.0f);
    backend::PushClipRect(...);   // 需要裁剪时自己配对
    backend::TextUnformatted(label);
}
```

## 12.2 放入静态树

自定义控件与内置控件没有区别，直接作为模板参数进树，用 `at<...>()` 配置：

```cpp
VBox<Id("root"), MyWidget<Id("my")>, Button<Id("ok")>> root;
root.at<Id("my")>().value = &v;
```

组合式控件可以暴露子控件访问器（如 `badgeRef()/textRef()`），也可以像框架容器那样
在类内实现 `at<...>()`。窗口挂载后每帧自动 `layout(root, contentRect)`。

## 12.3 动态包装

需要运行时增删时，把自定义控件交给 `AnyWidget`：

```cpp
auto p = std::make_unique<MyWidget<Id("my")>>();
p->value = &v;
RuntimeList<Id("list")> list;
AnyWidget any = AnyWidget::own(std::move(p));
any.idname = "my";
list.add(std::move(any));
```

## 12.4 自定义容器

容器的本质是"持有 `std::tuple<Children...>` 并实现 hint/draw/at"。
路径解析可直接复用框架导出的 `Mk::wg2::detail::childIndexById`：

```cpp
template<FixedString Id_, class... Children>
struct MyBox {
    static constexpr auto id = Id_;
    std::tuple<Children...> children;

    Size hint(const Size& avail) const {
        Size s{};
        std::apply([&](const auto&... c) {
            (s.h += Mk::wg2::hintOf(c, avail).h, ...);
        }, children);
        return s;
    }
    Policy policy() const { return Policy{}; }

    void draw(const Rect& r) {
        float y = r.y;
        std::apply([&](auto&... c) {
            (drawWidget(c, Rect{r.x, y, r.w, Mk::wg2::hintOf(c, Size{r.w, 0.0f}).h}),
             y += Mk::wg2::hintOf(c, Size{r.w, 0.0f}).h, ...);
        }, children);
    }

    template<FixedString Key>
    constexpr decltype(auto) at() & {
        constexpr std::size_t i = Mk::wg2::detail::childIndexById<Key, Children...>();
        return std::get<i>(children);
    }
    ChromeSlot chromeSlot{};
};
```

真实容器还要处理边距、间距、交叉轴对齐与裁剪；先看 `layout.cppm` 里的
`VBox/HBox` 实现，再决定自己实现哪一层。

## 练习

实现一个 `StatusDot` 控件：根据 `float*` 显示红/黄/绿三种颜色；
要求 `hint()` 固定一个圆点尺寸，`draw()` 用 `Canvas::window()` 画圆，
并让它能放进 `HBox` 与 `Label` 并排。
