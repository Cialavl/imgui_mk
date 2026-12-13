# 第 04 课：wg2 原子控件与状态外置

配套程序：`modules/lesson04.cppm` + `src/tutorial04_functional.cpp`，构建目标 `tutorial04`。
本课的核心只有一句：**控件不藏状态**。值放在你的变量里，控件只保存绑定指针；
同一变量可以被多个控件绑定，于是它们天然同帧联动。

## §4.1 指针绑定

```cpp
namespace AudioUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            sliderF("volume"_id), checkBox("mute"_id));
    }
    using View = decltype(layout())::View;
}

struct Audio {
    float volume = 0.6f;
    bool mute = false;
    AudioUI::View window;

    explicit Audio(Mk::window& win) : window(win.mountLayout(AudioUI::layout())) {
        using namespace Mk::ui;
        window["volume"_id].name = "音量";
        window["volume"_id].value = &volume;
        window["mute"_id].name = "静音";
        window["mute"_id].checked = &mute;
    }
};
```

`value`（滑块、输入框、进度条）与 `checked`（勾选框）都是**裸指针**。
控件不复制数据、不缓存状态，每次 `hint()`/`draw()` 都读你给的那块内存。

## §4.2 同变量多控件联动

如果布局中的 `panel` 和 `main` 各有一个 `volume` 滑块，两个路径可以引用同一个业务成员。

```cpp
window["panel"_id]["volume"_id].value = &volume;
window["main"_id]["volume"_id].value = &volume;
```

拖动任意一个滑块，另一个在同一帧跟随——不是事件同步，而是两处绘制读的是同一个 `float`。

配套程序里 `volA`（树顶部）与子窗口内的 `volB` 绑定同一个 `volume`，
拖任意一个，另一个立即变化。这就是"状态外置"最直接的收益。

## §4.3 自定义逻辑控件

控件不是库的专利：满足 `StaticWidget` 的普通 struct 就能进树。一个最小控件需要：

- `static constexpr auto id = Id;`
- `Size hint(const Size&) const;`（期望尺寸）
- `Policy policy() const;`（伸缩策略）
- `void draw(const Rect&);`（绘制 + 交互）
- `ChromeSlot chromeSlot{};`（引擎状态槽，必须内嵌）

```cpp
template<FixedString WId>
struct SineWave {
    static constexpr auto id = WId;   // 模板参数别叫 Id，避免遮蔽全局 Id("...")

    int* frames = nullptr;
    float* value = nullptr;

    Size hint(const Size&) const { return Size{0.0f, 20.0f}; }
    Policy policy() const { return Policy{}; }

    void draw(const Rect&) {
        *value = 0.5f + 0.5f * std::sin(static_cast<float>(*frames) * 0.05f);
        char buf[64];
        std::snprintf(buf, sizeof buf, "正弦值 %.3f", static_cast<double>(*value));
        Mk::wg2::backend::TextUnformatted(buf);   // 框架后端入口，不在公开模块里直接调原生 API
    }
    ChromeSlot chromeSlot{};
};
```

注意两点：

1. 自定义控件通过 `ChromeSlot chromeSlot{}` 保存状态。显隐、禁用和尺寸
   都通过 `setVisible()` / `setEnabled()` / `setSizeOverrides()` 等自由函数操作（第 05、07 课）。
2. 绘制一律走 `Mk::wg2::backend::` 同名入口（`TextUnformatted`、`Draw*`、`Button` …），
   公开模块里不允许出现 `ImGui::` 调用。

## §4.4 常用原子

| 控件 | 主要绑定/成员 |
|---|---|
| `Label` / `LabelText` / `TextColored` | `text` / `name+value+valueFn` / `text+Vec4 color` |
| `Button` / `SmallButton` | `label` + `onClick` |
| `SliderF` / `SliderInt` / `DragF` / `DragI` | `value`、`mn`、`mx`、`format`、`onChange` |
| `InputText<Id,N>` / `InputTextString` / `InputInt` / `InputFloat` | `name`、`value`、`onChange` |
| `CheckBox` / `RadioGroup` / `Combo` / `ListBox` | `checked` / `current` + `items` + `count` |
| `ProgressBar` | `fraction`（或 `fractionFn` 拉取式） |

完整目录见第 06 课与附录 A。

## 练习

1. 给 `SineWave` 增加频率字段，并绑一个 `SliderF` 调它。
2. 观察两个滑块绑定同一变量、另一个绑定不同变量的行为。
3. 把 `SineWave` 的 `draw()` 改成用 `Canvas::window()` 自绘一条正弦曲线。
