# 第 03 课　静态控件树与成员视图

[配套程序](../modules/lesson03.cppm) 的构建目标是 `tutorial03`。本课用一个设置窗口说明，如何让构造函数和其他成员函数访问同一批控件。

## 3.1 在布局中声明路径

`layout()` 生成布局描述。布局中的直接子项必须使用不同的 ID。不同分支可以各有一个 `"save"_id`。

```cpp
import std;
import mkui;

namespace SettingsUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            label("title"_id, "设置"),
            row("toolbar"_id).children(
                button("save"_id, "保存"),
                button("cancel"_id, "取消")));
    }
    using View = decltype(layout())::View;
}
```

`decltype(layout())` 只推导类型。创建窗口时才会执行 `layout()`，每个窗口各自拥有一份控件树。

## 3.2 保存视图并在成员函数中使用

```cpp
struct Settings {
    SettingsUI::View window;

    explicit Settings(Mk::window& w) : window(w.mountLayout(SettingsUI::layout())) {
        using namespace Mk::ui;
        window["toolbar"_id]["save"_id].onClick([this] { saved(); });
        window["toolbar"_id]["cancel"_id].onClick([this] { window.requestClose(); });
    }

    void saved() {
        using namespace Mk::ui;
        window["title"_id].text = "已保存";
        window["toolbar"_id]["save"_id].enabled = false;
    }
};
```

每个下标只匹配一层。编译器会检查 `toolbar` 下有没有 `save`，也会检查按钮是否支持 `enabled`。根本身通过 `window.root()` 访问。临时使用的控件引用只在对应内容存活时有效。

## 3.3 创建窗口

```cpp
int main() {
    auto& engine = Mk::engine();
    auto screen = engine.create<Settings>("设置", 800, 480);
    screen.show();
    return engine.run();
}
```

窗口在绘制时复用同一份树。需要替换整块内容时保留 `window.slot()`，并保存 `replaceLayout` 返回的新视图。动态增删列表项见[第 10 课](lesson-10-bridges.md)。

## 练习

1. 在 `toolbar` 内添加一个“恢复默认”按钮，在成员函数里更新标题。
2. 尝试从根直接访问 `"save"_id`，观察编译器给出的路径错误。
3. 参照[分模块计数器](../../examples/modular_counter/)将工具栏提取到独立文件。
