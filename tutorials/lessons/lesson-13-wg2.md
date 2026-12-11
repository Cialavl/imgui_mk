# 第 13 课：wg2 静态树 + 动态列表 opt-in

配套程序：`modules/lesson13.cppm` + `src/tutorial13_wg2.cpp`，构建目标 `tutorial13`。
本课是全书控件篇的收束：`Mk::wg2` 是当前唯一的控件层（旧 `Mk::wg` 控件层
及兼容层已移除），普通控件是直接模板 struct，静态树经
`VBox<Id("..."), ...>` 编译期组合、字符串路径访问；只有真正需要运行时增删的
列表才使用 `RuntimeList`。

## 静态树

```cpp
// tutorials/modules/lesson13.cppm（节选）
export module mkui_tutorial.lesson13;

import std;
import mkui;

using namespace Mk::wg2;

using Root = VBox<
    Id("root"),
    LabelText<Id("status")>,
    HBox<Id("toolbar"),
        Button<Id("add")>,
        Button<Id("del")>,
        Button<Id("toggle")>
    >,
    VBox<Id("settings"),
        Label<Id("hint")>,
        SliderF<Id("volume")>,
        CheckBox<Id("mute")>
    >,
    SubWindow<Id("listwin"), RuntimeList<Id("list")>>
>;
```

配置全部走编译期路径，`child<数字下标>` 那种写法已经不需要：

```cpp
Root root;
root.at<Id("toolbar"), Id("add")>().label = "添加";
root.at<Id("settings"), Id("volume")>().value = &volume;
```

## 动态列表 opt-in

`RuntimeList` 是静态树里常用的动态入口：它内部用 `AnyWidget` 做类型擦除，
保留渲染期安全增删（pending + 墓碑），普通控件不携带这些能力。

```cpp
root.at<Id("toolbar"), Id("add")>().onClick = [&] {
    ++added;
    auto label = std::make_unique<Label<Id("item")>>("列表项 #" + std::to_string(added));
    AnyWidget any = AnyWidget::own(std::move(label));
    any.idname = "item" + std::to_string(added);
    root.at<Id("listwin"), Id("list")>().add(std::move(any));
};

root.at<Id("toolbar"), Id("del")>().onClick = [&] {
    root.at<Id("listwin"), Id("list")>().removeLast();
};
```

## 布局入口

```cpp
mainWindow.setCentralWidget(root);   // 窗口每帧自动 layout(root, contentRect)
Mk::mkui<Mk::window>::run();         // 引擎循环
```

需要手动布局时（测试/自绘宿主）直接 `layout(root, hostRect)`；
静态树本身不依赖窗口，只依赖一个每帧给它的矩形。
