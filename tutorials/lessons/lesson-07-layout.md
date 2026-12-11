# 第 07 课：布局系统

配套程序：`modules/lesson07.cppm` + `src/tutorial07_layout.cpp`，构建目标 `tutorial07`。
wg2 布局容器是编译期模板，子节点经模板参数传入；容器自己实现
`hint(avail)`（期望尺寸）与 `draw(host)`（求解 + 递归绘制），应用不写布局循环。

## §7.1 VBox / HBox

```cpp
VBox<Id("col"), Label<Id("a")>, Label<Id("b")>> col;
HBox<Id("row"), Label<Id("l")>, Button<Id("r")>> row;
```

布局分两遍：

1. **measure（hint）**：父容器把可用尺寸传下来，子项各自报期望尺寸；
2. **arrange + draw**：父容器按 `Policy` 与尺寸覆盖求解每条轨道，再给每个子项
   一个最终 `Rect` 调 `drawWidget(child, rect)`。

容器的 `spacing` / `marginX` / `marginY` 默认 `-1`，表示取主题的
`ItemSpacing` / `WindowPadding`；显式赋值即可局部覆盖：

```cpp
root.at<Id("row")>().spacing = 10.0f;
root.at<Id("row")>().marginX = 0.0f;   // 整行贴边
```

## §7.2 尺寸覆盖与 stretch

旧教程的 `.state.size.fixedW` / `.state.stretch` 已删除，改成
`sizeOf()` / `setStretch()` 等自由函数（都接受任意静态控件，包括容器本身）：

```cpp
// widget 泛指任意静态控件/容器；下面用具体路径示例
sizeOf(root.at<Id("row"), Id("nav")>()).fixedW = 160.0f;   // 固定宽
sizeOf(widget).fixedWEm = 10.0f;                            // 按字号倍数固定宽（DPI/换字号自动跟随）
setStretch(root.at<Id("row"), Id("main")>(), 2.0f);         // 伸缩权重 2
setStretch(root.at<Id("row"), Id("side")>(), 1.0f);         // 伸缩权重 1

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
Grid<Id("grid"), A, B, C, D> grid;
grid.cols = 2;               // 固定列数，行高取该行最大子项
grid.spacing = 10.0f;

Wrap<Id("wrap"), A, B, C, D> wrap;   // 流式换行（宽度不够自动换行）

SplitH<Id("sh"), A, B> sh;           // HBox 别名（语义化命名）
SplitV<Id("sv"), A, B> sv;           // VBox 别名

Overlay<Id("ov"), A, B> ov;          // 叠放：所有子项拿同一个矩形
Offset<Id("off"), Button<Id("b")>> off;   // 平移装饰器：dxEm/dyEm 按字号换算
```

`Overlay` 叠放时用 `Offset` 把元素错开（例如把按钮压在文本右下角）：

```cpp
root.at<Id("ov"), Id("off")>().dxEm = 8.0f;
root.at<Id("ov"), Id("off")>().dyEm = 1.2f;
root.at<Id("ov"), Id("off")>().child.label = "浮在上层的按钮";
```

## 练习

1. 在 `VBox` 中嵌 `HBox`，再嵌 `Grid`，观察 `hint` 递归。
2. 给某个子节点设置 `fixedW` 和 `stretch`，观察剩余空间分配。
3. 把 `fixedW` 换成 `fixedWEm`，再用第 08 课的 `rescale()` 改字号，观察宽度是否跟随。
