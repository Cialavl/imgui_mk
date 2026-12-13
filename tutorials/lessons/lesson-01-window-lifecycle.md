# 第 01 课　窗口生命周期

[配套程序](../modules/lesson01.cppm) 同时提供系统关闭按钮和界面内的关闭按钮。勾选“暂时拒绝关闭”，验证两条路径都受同一个决定控制。

## 创建、显示和关闭

屏幕在 `explicit Lesson01(Mk::window& win)` 内挂载布局并保存 `Lesson01UI::View window` 并显式登记回调。引擎在构造完成后绑定树，随后发布窗口句柄。窗口初始隐藏，由调用方调用 `show()`。显示与隐藏可重复发生，控件与回调只需要配置一次。

```cpp
explicit Lesson01(Mk::window& win) : window(win.mountLayout(Lesson01UI::layout())) {
    using namespace Mk::ui;
    window["requestClose"_id].onClick([this] { window.requestClose(); });
    window.onCloseRequest([this] {
        return vetoMode ? Mk::CloseAction::Reject : Mk::CloseAction::Close;
    });
}
```

| 决定 | 后续行为 |
|---|---|
| `Reject` | 保持当前状态，用户可继续操作 |
| `Hide` | 暂停绘制，保留数据与消息队列，可再次显示 |
| `Close` | 停止新投递，取消未开始的任务，按子先父后清理 |

需要观察显示、隐藏和尺寸变化时，分别登记 `onShow`、`onHide`、`onResize`。`onClosing` 只在确定关闭后调用，此时可以读取窗口布局。已关闭的 `WindowHandle` 不会指向复用槽位的新实例。

## 练习

改成关闭时返回 `Hide` 的子窗口，给父窗口添加重新显示它的按钮。参见[第 09 课](lesson-09-multi-window.md)。应用退出调用 `Mk::engine().quit()`，只有所有顶层窗口都同意关闭时才统一退出。
