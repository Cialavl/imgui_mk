# 第 02 课　控件的存活期与每帧更新

[配套程序](../modules/lesson02.cppm) 的构建目标是 `tutorial02`。观察计数器、条件文本、进度条和输入框，可以分别观察控件何时创建、业务状态何时变化、当前帧何时读取它。

## 2.1 窗口持有控件，绘制时读取数据

`Lesson02UI::layout()` 声明布局。构造函数通过 `window(win.mountLayout(Lesson02UI::layout()))` 初始化 `Lesson02UI::View window`。屏幕保存点击次数和显隐状态。点击按钮时回调修改成员，绘制时从同一份数据读取文本。

```cpp
using namespace Mk::ui;
window["counter"_id]["click"_id].onClick([this] { ++clicks; });
window["counter"_id]["clicks"_id].valueFn = [this] {
    return std::to_string(clicks);
};
```

MKUI 保留控件树。宿主需要绘制时，框架为当前帧向 Dear ImGui 提交可见内容。下一帧会复用已有控件和输入缓冲。

## 2.2 回调与借用

把 `int clicks{};`、`bool showText = true;` 等状态声明为屏幕成员。传给控件的指针、引用以及回调捕获必须覆盖实际使用期。构造函数中的普通局部变量会在构造结束时销毁。

```cpp
window["toggle"_id].checked = &showText;
setVisibleFn(window["cond"_id], [this] { return showText; });
window["echo"_id].valueFn = [this] {
    return std::string(window["edit"_id].c_str());
};
```

当 `showText` 为假时，条件文本不参与测量、绘制和命中。恢复可见后仍是原来的控件。若某块内容可能被替换，延迟操作前应检查对应的 `View::valid()` 或之前保存的节点弱引用。

## 2.3 帧回调与按需绘制

`valueFn`、`textFn` 和 `fractionFn` 只负责取值。测量与绘制可能共享计算结果，这些函数应避免修改模型或发起 I/O。需要在布局前更新模型时，可以在构造函数中登记 `window.onFrame(...)`。

```cpp
window["frames"_id].valueFn = [this] {
    return std::to_string(window.frameIndex());
};
window["bar"_id].fractionFn = [this] {
    return 0.5f + 0.5f * std::sin(static_cast<float>(window.frameIndex()) * 0.05f);
};
```

取值函数只在框架需要数据时执行。需要持续播放动画时，可在开始时调用 `window.setContinuousRendering(true)`，结束时将其关闭。偶发的模型更新可通过 `window.requestFrame()` 请求一帧。按实际时间计时请使用单调时钟，帧号只表示绘制次数。

## 2.4 实验

1. 点击计数按钮一次，观察窗口继续绘制时点击次数是否保持不变。
2. 切换条件文本，观察原有空间如何重新分配。
3. 在输入框写入文字，切换显隐后确认输入内容仍在。
4. 用 `std::chrono::steady_clock` 实现 5 秒倒计时，在结束时停止连续绘制。

下一课介绍[静态布局与成员视图](lesson-03-oop-widget-tree.md)。需要运行时增删的部分见[动态列表](lesson-13-wg2.md)。
