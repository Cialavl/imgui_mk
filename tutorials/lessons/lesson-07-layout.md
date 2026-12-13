# 第 07 课：布局系统

配套程序：`modules/lesson07.cppm` + `src/tutorial07_layout.cpp`，构建目标 `tutorial07`。
`column` 和 `row` 声明布局方向。控件树由窗口持有，布局容器负责测量子项并分配矩形。

## §7.1 行列布局

```cpp
namespace WorkUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            row("row"_id).children(
                label("nav"_id, "导航"),
                label("main"_id, "正文"),
                button("side"_id, "工具")),
            grid("grid"_id, label("a"_id, "A"), label("b"_id, "B")),
            wrap("wrap"_id, button("c"_id, "C"), button("d"_id, "D")),
            overlay("ov"_id).children(
                label("base"_id, "背景"),
                offset("off"_id, button("b"_id, "按钮"))));
    }
    using View = decltype(layout())::View;
}
```

后文在构造函数中配置已挂载的 `WorkUI::View window`，使用 `using namespace Mk::ui;`。

布局分两遍：

1. **measure（hint）**：父容器把可用尺寸传下来，子项各自报期望尺寸；
2. **arrange + draw**：父容器按 `Policy` 与尺寸覆盖求解每条轨道，再给每个子项
   一个最终 `Rect` 调 `drawWidget(child, rect)`。

容器的 `spacing` / `marginX` / `marginY` 默认 `-1`，表示取主题的
`ItemSpacing` / `WindowPadding`；显式赋值即可局部覆盖：

```cpp
window["row"_id].spacing = 10.0f;
window["row"_id].marginX = 0.0f;   // 整行贴边
```

## §7.2 尺寸覆盖与 stretch

`sizeOf(w)` 只读。`setSizeOverrides(w, size)` 替换整份尺寸覆盖，若要保留其他字段，先复制再修改。`setStretch(w, n)` 负责设置伸缩权重。这些函数都能用于静态控件和容器。

```cpp
setSizeOverrides(window["row"_id]["nav"_id], {.fixedW = 160.0f});
auto size = sizeOf(widget);
size.fixedWEm = 10.0f;  // 按字号倍数固定宽
setSizeOverrides(widget, size);
setStretch(window["row"_id]["main"_id], 2.0f);         // 伸缩权重 2
setStretch(window["row"_id]["side"_id], 1.0f);         // 伸缩权重 1

setMinSize(widget, 120.0f, 0.0f);   // 对应 SizeOverrides::minW/minH
setMaxSize(widget, 480.0f, 0.0f);
setPrefSize(widget, 240.0f, 0.0f);
setFixedSize(widget, 160.0f, 24.0f);
```

`SizeOverrides` 支持的字段（像素值；带 `Em` 后缀的是字号倍数，换字号后自动换算）：

```text
fixedW / fixedH      prefW / prefH      minW / minH      maxW / maxH
fixedWEm / fixedHEm  prefWEm / prefHEm  minWEm / minHEm  maxWEm / maxHEm
```

求解顺序：先按 `hint` 求和；空间不足时按可收缩量向 `min` 收缩；有剩余时按
`stretch` 权重分配，其次按 `Policy::Expanding` 均分，最后才给普通可增长子项。

## §7.3 其他布局

```cpp
window["grid"_id].cols = 2;
window["grid"_id].spacing = 10.0f;
```

`grid` 按固定列数排布，每行高度取本行子项的最大高度。`wrap` 在剩余宽度不足时自动换行。`overlay` 让多个子项共用一个矩形，用 `offset` 把元素错开。

```cpp
window["ov"_id]["off"_id].dxEm = 8.0f;
window["ov"_id]["off"_id].dyEm = 1.2f;
window["ov"_id]["off"_id]["b"_id].label = "浮在上层的按钮";
```

## 练习

1. 在 `VBox` 中嵌 `HBox`，再嵌 `Grid`，观察 `hint` 递归。
2. 给某个子节点设置 `fixedW` 和 `stretch`，观察剩余空间分配。
3. 把 `fixedW` 换成 `fixedWEm`，再用第 08 课的 `rescale()` 改字号，观察宽度是否跟随。
