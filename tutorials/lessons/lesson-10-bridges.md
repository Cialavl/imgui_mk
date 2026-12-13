# 第 10 课：桥接与动态树

配套程序：`modules/lesson10.cppm` + `src/tutorial10_bridges.cpp`，构建目标 `tutorial10`。
wg2 静态树覆盖大多数界面；只有真正需要运行时增删/异构项时才 opt-in 动态容器。
动态能力不是普通控件的默认负担——静态控件不携带 `Vector`、墓碑等运行时结构。

## §10.1 RuntimeList

`RuntimeList` 是动态垂直列表，用类型擦除包装 `AnyWidget` 持有任意静态控件：

```cpp
// 将 runtimeList("list"_id) 放入布局。
auto& list = window["list"_id];

auto item = std::make_unique<Label<Id("item")>>();
item->text = "新项";
AnyWidget any = AnyWidget::own(std::move(item));
any.idname = "item1";          // 运行时查找键（findById）
list.add(std::move(any));      // 渲染回调内 add：先进 pending，下一帧提交
list.removeLast();             // 渲染期删除：墓碑，不搬移正在遍历的 vector
list.clear();                  // 渲染期清空：帧末统一回收
```

`add/remove/clear` 在渲染回调内安全，是 `RuntimeList` 相对静态树多付的成本，
也是它存在的理由。`AnyWidget::own` 只能包满足 `StaticWidget` 的类型（hint/policy/draw
+ `ChromeSlot`）。

## §10.2 RuntimeTabs

```cpp
// 将 runtimeTabs("tabs"_id) 放入布局。
auto& tabs = window["tabs"_id];
tabs.add("页 A", AnyWidget::own(std::make_unique<Label<Id("a")>>("A")));
tabs.add("页 B", AnyWidget::own(std::make_unique<Label<Id("b")>>("B")));
```

`RuntimeTabs` 内部用原生页签栏 + 页签标题；`TabItemFlags` 仍是
`tabitemflags::` 命名空间里的常量。关闭页签时把标题写进 `closeRequest`
并让对应页持有 `open` 指针（与静态 `TabBar` 的关闭语义一致）。

## §10.3 RuntimeGrid

```cpp
// 将 runtimeGrid("grid"_id) 放入布局。
auto& grid = window["grid"_id];
grid.cols = 2;
grid.add(AnyWidget::own(std::make_unique<Button<Id("b")>>()));
```

## §10.4 裸绘制桥

需要在一段布局矩形里直接调后端画图/提交原生 item 时，用 `FnWidget`：

```cpp
auto drawer = [] {
    Mk::wg2::backend::TextUnformatted("hello");
};
auto spec = drawWith("fn"_id, drawer);
```

`FnWidget` 的 `draw(Rect)` 会先把光标定位到矩形左上角再调用你的 callable，
因此内部使用 `backend::` 的流式入口即可（不要写 `ImGui::`）。
如果只是"一段按矩形画的自定义内容"，更推荐第 12 课的自定义控件；
只有画面完全由回调驱动、没有状态协议时才用 `FnWidget`。

## 练习

用 `RuntimeList` 做一个按钮添加/删除列表，并把列表嵌在静态 `VBox` 中；
再给每行加一个删除按钮（`AnyWidget` 里包一个 `HBox<Label, Button>`）。
