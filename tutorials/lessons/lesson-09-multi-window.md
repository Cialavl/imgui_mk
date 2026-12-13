# 第 09 课　多窗口与共享状态

[配套程序](../modules/lesson09.cppm) 用一个主窗口和一个检查器展示同一组点击次数和音量。主窗口可以修改数据，检查器负责读取。

## §9.1 创建子窗口

```cpp
auto& engine = Mk::engine();
auto main = engine.create<Dashboard>("教程09：多窗口", 1100, 800);
auto inspector = main.createChild<Inspector>("检查器", Mk::Floating().size(460, 640).center());
main.get()->inspector = inspector.id();
inspector.get()->owner = main.id();
main.show();
inspector.show();
return engine.run();
```

`createChild` 确定父子关系，`Floating` 决定承载方式。改成 `Mk::Embedded::right(320)` 可以让检查器停靠在父窗口右侧。子窗口也可在运行中调用 `floatOut` 或 `dock`，期间保留逻辑 ID。

## §9.2 每个窗口拥有自己的控件树

`Dashboard` 保存 `DashboardUI::View window`，`Inspector` 保存 `InspectorUI::View window`。两个构造函数分别通过 `win.mountLayout(...)` 创建本窗内容并绑定事件和值。每个窗口有自己的事件通道、帧计数和调度节奏。

## §9.3 共享状态

`Dashboard` 持有 `AppState state`。检查器只保存主窗口 ID，在 UI 线程按需读取当前实例。

```cpp
window["bar"_id].fractionFn = [this] {
    auto* host = Mk::engine().find<Dashboard>(owner);
    return host ? host->state.volume : 0.0f;
};
```

主窗口更新数据后调用 `refreshInspector()`，通过 `getWindow(inspector)` 取回检查器并调用 `requestFrame()`。检查器即使处于空闲状态也能看到更新。窗口失效时跳过本次通知。后台线程用 `handle.endpoint<Message>()`，避免跨线程访问界面对象。

## §9.4 隐藏与退出

```cpp
win.onCloseRequest([] { return Mk::CloseAction::Hide; });
```

检查器收到关闭请求时返回 `Hide`，保持窗口和订阅。主窗口的“显示检查器”按钮调用 `show()` 恢复它。主窗口真正退出时，引擎先清理检查器，再销毁主窗口的状态。此时不会因检查器的隐藏策略而阻止退出。

## 练习

1. 隐藏检查器后多次点击计数按钮，重新显示时核对数值。
2. 新建第二个独立主窗口及其检查器，验证两组状态互不影响。
