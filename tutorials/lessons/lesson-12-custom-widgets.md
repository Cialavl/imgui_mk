# 第 12 课：扩展你自己的 wg2 控件

配套程序：`modules/lesson12.cppm` + `src/tutorial12_custom.cpp`，构建目标 `tutorial12`。
wg2 自定义控件就是满足 `StaticWidget` concept 的普通 struct。布局中的 `component` 为每个位置提供独立工厂。

## 12.1 控件协议

一个控件必须提供：

```cpp
ChromeSlot chromeSlot{};                 // 状态槽：进树控件必须持有
Size hint(const Size& avail) const;      // 期望尺寸（可读 avail）
Policy policy() const;                   // 伸缩策略
void draw(const Rect& r);                // 在给定矩形里绘制/交互
```

少了 `chromeSlot` 时 `StaticWidget` concept 不成立，编译期就直接报错——
这是新协议的准入条件，也是"控件状态随对象生命周期"的载体。

一个组合式自定义控件（内部还是框架控件）：

```cpp
struct BadgeRow {
    ChromeSlot chromeSlot{};
    Label<Id("badge")> badge;
    Label<Id("text")> text;
    float gap = 8.0f;

    void visitChildren(auto visit) { visit(badge); visit(text); }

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

用 `component` 将位置 ID 和工厂交给布局。工厂在挂载时调用一次。组件可以有构造参数，也可以禁止复制和移动。

```cpp
namespace BadgeUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            component("badge"_id, [] { return BadgeRow{}; }),
            button("ok"_id, "确定"));
    }
    using View = decltype(layout())::View;
}
```

屏幕保存 `BadgeUI::View window`。挂载后可用 `window["badge"_id].text.text = "就绪"` 修改徽标文字。组件内部手工持有的子节点应通过 `visitChildren` 公开，见[配套模块](../modules/lesson12.cppm)。

## 12.3 动态包装

需要运行时增删时，把自定义控件交给 `AnyWidget`：

```cpp
// 在布局中声明 runtimeList("list"_id)。
auto item = std::make_unique<BadgeRow>();
item->text.text = "就绪";
auto entry = AnyWidget::own(std::move(item));
entry.idname = "status";
window["list"_id].add(std::move(entry));
```

## 12.4 组合已有布局

需要一个能继续用下标访问的组件时，可以将静态子树作为 `root` 成员，让组件把下标转交给它。框架会沿着 `root` 绑定和解绑。手工保存多个独立子控件时，使用前面的 `visitChildren` 约定。

```cpp
namespace DetailsUI {
    auto layout() {
        using namespace Mk::ui;
        return row("fields"_id).children(
            label("name"_id, "状态"),
            label("value"_id, "就绪"));
    }
}

struct Details {
    Mk::wg2::ChromeSlot chromeSlot{};
    decltype(Mk::ui::part(DetailsUI::layout())) root{DetailsUI::layout()};

    decltype(auto) operator[](auto key) & { return root[key]; }
};
```

将 `component("details"_id, [] { return Details{}; })` 放进窗口布局后，可写 `window["details"_id]["value"_id].text = "完成";`。需要自行计算子控件矩形时，参考 [layout.cppm](../../imgui_mk/modules/layout.cppm) 中的行列布局实现。

## 练习

实现一个 `StatusDot` 控件：根据 `float*` 显示红/黄/绿三种颜色；
要求 `hint()` 固定一个圆点尺寸，`draw()` 用 `Canvas::window()` 画圆，
通过 `component` 把它放进 `row`，与 `label` 并排。
