# 第 05 课：组合与装饰件

配套程序：`modules/lesson05.cppm` + `src/tutorial05_combinators.cpp`，构建目标 `tutorial05`。
装饰件包裹一个子控件，改变布局、外观或交互方式。使用 `window["tip"_id]["lbl"_id]` 可逐层访问子项。

## §5.1 启用和显隐

可以用以下函数设置控件状态。

```cpp
setEnabled(widget, false);   // 灰色但可见：参与布局、不响应交互
setVisible(widget, false);   // 不渲染、不参与布局、不占位（静态一次设置）
setVisibleFn(widget, [&] { return isAdmin; });   // 每帧求值的拉取式显隐
```

三种"看不见"的语义不同，别混用：`setEnabled` 是禁用，`setVisible` 是隐藏，
`setVisibleFn` 是"显隐由谓词每帧决定"。

## §5.2 条件显隐

下列片段使用这份布局。将它挂载到窗口并保存成员视图，参考[第 03 课](lesson-03-oop-widget-tree.md)。

```cpp
namespace OptionsUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            textColored("dangerText"_id),
            itemWidth("width"_id, dragF("drag"_id)),
            tooltip("tip"_id, label("lbl"_id, "悬停我看提示")),
            colored("col"_id, button("btn"_id, "确定")),
            indent("ind"_id, label("il"_id, "缩进文本")),
            ellipsisLabel("path"_id));
    }
    using View = decltype(layout())::View;
}
```

在构造函数中把可见性连接到业务状态。

```cpp
using namespace Mk::ui;
auto& danger = window["dangerText"_id];
danger.text = "危险操作，仅管理员可见";
danger.color = Vec4(0.9f, 0.4f, 0.4f, 1.0f);
setVisibleFn(danger, [this] { return isAdmin; });
```

配套程序里"危险操作"整段、以及"高级参数"滑块都用这种方式随状态显隐。

## §5.3 ItemWidth

`ItemWidth` 是单子装饰器，给子控件一个固定绘制宽度：

```cpp
auto& iw = window["width"_id];
iw.width = 220.0f;
iw["drag"_id].value = &v;
```

嵌套时同样逐层：`window["width"_id]["drag"_id]`。
如果你只是想让某个控件在布局里占固定宽，优先用 `setSizeOverrides(w, {.fixedW = 160.0f})`（第 07 课）——
`ItemWidth` 影响的是原生 item 宽度，不改变布局求解。

## §5.4 Tooltip / Colored / Indent / EllipsisLabel

```cpp
window["tip"_id].text = "悬停提示";
window["col"_id].color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);
window["ind"_id].amount = 24.0f;
window["path"_id].text = "C:\\Examples\\file.txt";
```

装饰件可以嵌套。通过 `window["tip"_id]["lbl"_id]` 访问提示框内的文字控件。

## 练习

1. 把"危险操作"的 `setVisibleFn` 谓词换成 `setVisible`，观察"隐藏后还占不占位"。
2. 把同一个按钮先包 `Colored` 再包 `Tooltip`，并用连续下标访问内层按钮。
3. 用 `EllipsisLabel` 显示一段会随 `mainWindow.contentRect()` 变宽的路径。
