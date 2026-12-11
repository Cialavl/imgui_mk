# 第 09 课：多窗口编程

配套程序：`modules/lesson09.cppm` + `src/tutorial09_multiwindow.cpp`，构建目标 `tutorial09`。
每个顶层窗口拥有独立的渲染上下文（GLFW 窗口与 ImGui 上下文由 `window::Impl`
在实现单元里持有）；窗口之间不共享控件树，但可以共享**外置状态**或引擎注册表中的
共享对象，从而实时联动。

## §9.1 创建子窗口

```cpp
Mk::window inspector("Inspector", 420, 640);
inspector.setAutoScaleFont(true);
```

`Mk::window` 构造即创建原生窗口并注册进 `Mk::mkui<Mk::window>` 引擎；
`MainWindow` 只是"创建 + 转发 API + 挂中央视图"的便捷组件，二者可混用。

## §9.2 wg2 中央挂载

```cpp
VBox<Id("ins"), Label<Id("title")>, LabelText<Id("stats")>> insRoot;
inspector.setCentralWidget(insRoot);
```

`setCentralWidget` 保存根对象地址，窗口每帧自动 `layout(root, contentRect)`，
应用侧零回调。需要"每帧逻辑"（拉数据、计时、动画推进）时用注册式回调，
不要往树里塞伪控件：

```cpp
inspector.onFrame([&] { /* 每帧、布局之前执行，改状态后本帧几何立即用新值 */ });
```

## §9.3 共享状态

两种做法：

```cpp
// A. 简单共享：两个窗口的控件绑同一批外部变量（变量须活过 run()）
float volume = 0.6f;
root.at<Id("volume")>().value = &volume;
insRoot.at<Id("volume")>().value = &volume;

// B. 引擎注册表：主窗口构造时创建并注册，任何窗口都能取到同一实例
struct AppState { int clicks = 0; float volume = 0.5f; };

Mk::MainWindow<Mk::window, AppState> mainWindow("主窗口", 1100, 800);
AppState& s = mainWindow.state<AppState>();
AppState& same = Mk::mkui<Mk::window>::RegistrationWindow().state<AppState>();
```

B 方案不要求变量在 `main` 栈上，适合 gallery 那种"30 个页面共享主题/设置"的场景；
未注册就取用会抛异常（fail-fast），比空指针更早暴露装配顺序问题。

## §9.4 挂载与隐藏

```cpp
// 子窗口挂到父窗口：父关闭 → 子跟随关闭；子窗口点 X = 隐藏（生命周期随父）
mainWindow.mountChild(inspector);

inspector.setCloseHides(true);   // X 否决模式：点 X 只隐藏
inspector.hide();                // 程序主动隐藏
inspector.show();                // 重新显示
const bool alive = inspector.valid();
const bool shown = inspector.visible();

// 原生句柄只作诊断/打印：返回 std::uintptr_t（关闭后为 0），不再暴露原生指针类型
const std::uintptr_t h = inspector.nativeWindowHandle();
```

检查器窗口的典型模式：`setCloseHides(true)` + 主窗口 `mountChild(inspector)`，
用户点 X 只是隐藏；主窗口关闭时引擎会带着子窗口一起退出。

## 练习

在两个窗口各放一个 `SliderF` 和 `LabelText`，全部绑定 `volume`；
再把 `LabelText` 换成 `ProgressBar`，观察两个窗口是否同帧刷新。
