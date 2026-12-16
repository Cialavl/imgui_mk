# 第 00 课　环境与第一个窗口

[配套程序](../modules/lesson00.cppm) 显示一行标题和当前帧号。先按[教程构建说明](../README.md#构建与运行)配置 SDK，构建 `tutorial00`。需要支持 Vulkan 呈现栅栏的图形设备。

## 创建屏幕

程序入口只需导入 `std` 和 `mkui`。下面是可以直接放进独立工程的简化版。

```cpp
import std;
import mkui;

namespace FirstUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            label("title"_id, "你好，MKUI"), labelText("frames"_id));
    }
}

struct FirstScreen {
    static constexpr auto title = "FirstScreen";
    Mk::View<FirstScreen> window;
    auto layout() { return FirstUI::layout(); }

    void init() {
        using namespace Mk::ui;
        window["frames"_id].name = "运行帧数";
        window["frames"_id].valueFn = [this] { return std::to_string(window.frameIndex()); };
        window.setContinuousRendering(true);
    }
};

int main() {
    auto& app = Mk::engine();
    Mk::Window<FirstScreen> screen(Mk::Floating{}.size(800, 480));
    screen.show();
    return app.run();
}
```

`Mk::Window<FirstScreen>` 装配布局后调用 `init()`。其他成员函数也能通过 `window["frames"_id]` 访问同一个控件。构造或挂载抛出异常时，调用方不会拿到半成品句柄。`show` 负责显示，`run` 驱动消息处理与绘制。这里启用连续渲染是为了让帧号持续变化。普通界面可保留按需绘制的默认值。

## 练习

加一个按钮，在 `init()` 中绑定 `[this] { window.close(); }`。下一课比较拒绝、隐藏和关闭的区别。
