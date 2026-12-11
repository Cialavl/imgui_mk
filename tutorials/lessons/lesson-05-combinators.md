# 第 05 课：组合与装饰件

配套程序：`modules/lesson05.cppm` + `src/tutorial05_combinators.cpp`，构建目标 `tutorial05`。
wg2 的装饰件都是编译期包装器：只包**一个**子控件，经模板参数传入，路径访问一层层
`child` 取下去。装饰件不改变控件的数据协议，只改变它参与布局/绘制的方式。

## §5.1 enabled / visible

旧教程里的 `widget.state.enabled` / `widget.state.visible` 已删除，改成自由函数：

```cpp
setEnabled(widget, false);   // 灰色但可见：参与布局、不响应交互
setVisible(widget, false);   // 不渲染、不参与布局、不占位（静态一次设置）
setVisibleFn(widget, [&] { return isAdmin; });   // 每帧求值的拉取式显隐
```

三种"看不见"的语义不同，别混用：`setEnabled` 是禁用，`setVisible` 是隐藏，
`setVisibleFn` 是"显隐由谓词每帧决定"。

## §5.2 条件显隐（原 When）

旧版 `When<Id, Child>` 已从框架删除，等价写法就是 `setVisibleFn`：
子控件直接进树，显隐不是第二棵树。

```cpp
TextColored<Id("dangerText")> dangerText;
dangerText.text = "危险操作：仅管理员可见";
dangerText.color = Vec4(0.9f, 0.4f, 0.4f, 1.0f);
// ... 把 dangerText 直接放进 VBox ...

setVisibleFn(dangerText, [&] { return isAdmin; });
```

配套程序里"危险操作"整段、以及"高级参数"滑块都用这种方式随状态显隐。

## §5.3 ItemWidth

`ItemWidth` 是单子装饰器，给子控件一个固定绘制宽度：

```cpp
ItemWidth<Id("width"), DragF<Id("drag")>> iw;
iw.width = 220.0f;
iw.child.value = &v;          // 装饰器用 .child 访问子控件
```

嵌套时同样逐层：`outer.child.at<...>()` 或直接 `outer.child`（单子）。
如果你只是想让某个控件在布局里占固定宽，优先用 `sizeOf(w).fixedW`（第 07 课）——
`ItemWidth` 影响的是原生 item 宽度，不改变布局求解。

## §5.4 Tooltip / Colored / Indent / EllipsisLabel

```cpp
Tooltip<Id("tip"), Label<Id("lbl")>> tip;
tip.text = "悬停提示";
tip.child.text = "悬停我看提示";

Colored<Id("col"), Button<Id("btn")>> col;
col.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);

Indent<Id("ind"), Label<Id("il")>> ind;
ind.amount = 24.0f;
ind.child.text = "缩进 24px";

EllipsisLabel<Id("path")> path;   // 超宽自动加省略号（按当前字体度量）
path.text = "C:\\Examples\\file.txt";
```

装饰件可以任意嵌套：`Tooltip<Id, Colored<Id, Indent<Id, Label>>`，
路径访问从外层往内层走（`tip.child.child.child`）。

## 练习

1. 把"危险操作"的 `setVisibleFn` 谓词换成 `setVisible`，观察"隐藏后还占不占位"。
2. 把同一个按钮先包 `Colored` 再包 `Tooltip`，并从外层 `child` 链访问回去。
3. 用 `EllipsisLabel` 显示一段会随 `mainWindow.contentRect()` 变宽的路径。
