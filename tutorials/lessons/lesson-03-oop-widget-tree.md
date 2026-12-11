# 第 03 课：wg2 静态对象树

配套程序：`modules/lesson03.cppm`（业务模块）+`src/tutorial03_oop_tree.cpp`（普通启动 TU），
构建目标 `tutorial03`。本课回答三个问题：控件为什么可以是普通 struct？
静态树怎么在编译期拼出来？运行时怎么按路径找到子控件？

## §3.1 控件 = 直接模板 struct

`Mk::wg2` 的控件没有基类、没有 `Control<Self>` 外壳、没有 `self`、没有 `node`。
一个控件就是一个模板 struct：数据成员 + `hint()` / `policy()` / `draw()` 三个协议函数，
外加一个 `ChromeSlot chromeSlot{}` 状态槽（引擎的度量缓存、显隐、禁用、几何缓存都放在这里）。

```cpp
// tutorials/modules/lesson03.cppm
export module mkui_tutorial.lesson03;

import std;
import mkui;

using namespace Mk::wg2;

export int run() {
    Label<Id("title")> title;
    title.text = "Hello wg2";

    Button<Id("ok")> ok;
    ok.label = "OK";
    ok.onClick = [] { /* ... */ };
    // ...
    return 0;
}
```

旧教程那种用预处理包含取得声明的写法已废弃：wg2 的公开接口现在分散在
`imgui_mk/modules/types.cppm`、`widget.cppm`、`layout.cppm` 与
`controls_*.cppm` 这些**接口分区**里，应用只写 `import std;` + `import mkui;`
就能拿到全部声明——主接口 `mkui.cppm` 负责重导出。

## §3.2 静态树组合

树通过模板参数在编译期拼装：

```cpp
using Toolbar = HBox<Id("toolbar"),
    Button<Id("save")>,
    Button<Id("cancel")>
>;

using Root = VBox<Id("root"),
    Label<Id("title")>,
    Toolbar          // 子树也是类型参数
>;

Root root;
```

子控件按类型编译期确定，没有运行时 `add()`；布局递归在 `draw()` 里自然发生。
需要运行时增删时才换成 `RuntimeList`（第 10 课），普通静态界面不付这个代价。

## §3.3 字符串路径访问

```cpp
root.at<Id("title")>().text = "设置";
root.at<Id("toolbar"), Id("save")>().label = "保存";
root.at<Id("toolbar"), Id("cancel")>().label = "取消";
```

`at<...>()` 是编译期展开的：路径拼错、ID 重复都会在编译期
`static_assert`（"static child id not found, or duplicate id"），不是运行期返回空指针。

## §3.4 渲染入口

静态树的根只要交给窗口，窗口每帧自动完成布局与绘制：

```cpp
// run() 内：把树挂到主窗口中央
mainWindow.setCentralWidget(root);

// 引擎循环：驱动所有已注册窗口，全部关闭后返回
Mk::mkui<Mk::window>::run();
```

`setCentralWidget(root)` 内部会保存根对象地址，每帧调用
`Mk::wg2::layout(root, contentRect)`。因此 `root` 必须与 `run()` 同寿
（对象地址同时是控件 ID 的稳定来源），不能是会先析构的临时对象。

> 手动布局的应用（例如自绘宿主、测试）直接调用 `layout(root, rect)` 即可；
> 窗口挂载只是"每帧替你调用一次"的糖。

## 练习

1. 给 `Root` 增加一个 `HBox`，并通过 `at<...>()` 配置子按钮。
2. 故意把 `at<Id("toolbar")>()` 写成不存在的 ID，观察编译错误。
3. 把 `Label` 换成 `LabelText`（带 `name` + 拉取式 `valueFn`），观察 `hint()` 的差异。
