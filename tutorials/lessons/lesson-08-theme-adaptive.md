# 第 08 课：主题与自适应

配套程序：`modules/lesson08.cppm` + `src/tutorial08_theme.cpp`，构建目标 `tutorial08`。
主题与字体相关声明都在接口分区 `imgui_mk/modules/style.cppm`（`mkui:style`），
实现单元在 `imgui_mk/src/style.cpp`、`fonts.cpp`、`texture.cpp`。

## §8.1 设置全局主题

```cpp
import std;
import mkui;

using namespace Mk::wg2;

// 必须在第一个窗口创建前设置：窗口创建时会把默认主题应用到自己的渲染上下文
setDefaultTheme(scaledForMonitor(Theme::dark()));
```

`Theme` 是纯值类型：颜色（`Vec4`）+ 几何（圆角、内边距、字号、密度）。
`Theme::dark()` / `Theme::light()` 是预设，`withAccent()` / `withRounding()` /
`withFontSize()` 等是链式派生，返回新值、不改原值：

```cpp
Theme t = Theme::dark().withAccent(Vec4(0.95f, 0.55f, 0.15f, 1.0f));
setDefaultTheme(scaledForMonitor(t));
```

旧写法里的 `Mk::wg::setDefaultTheme` / `Mk::wg::Theme` 已并入 `Mk::wg2`；
`scaledForMonitor(t)` 按主显示器 DPI 派生出一份适合当前屏幕的主题副本。

## §8.2 运行时换肤

每个原生宿主有独立的渲染上下文。在 `init()` 中用 `auto& mainWindow = window.host();` 取得本窗的宿主接口。内嵌窗共享宿主的上下文。

```cpp
// 本窗口换肤：字体不动，几何按当前生效字号推导
mainWindow.setTheme(Theme::light());
mainWindow.setTheme(theme.withAccent(Vec4(1.0f, 0.0f, 0.0f, 1.0f)));

// 手动应用主题到"当前绘制上下文"（自绘宿主/测试用；窗口内部由实现单元完成）
applyTheme(Theme::dark());
```

需要同步多个窗口时，由应用向对应窗口的 `endpoint<Mk::ThemeChanged>()` 投递消息，在各自屏幕的 `onMessage` 中应用主题。

## §8.3 字号自适应

```cpp
mainWindow.rescale(24.0f);          // 文字、控件、间距、边距等比缩放（下一帧生效）
mainWindow.setAutoScaleFont(true);  // 跨屏 DPI + 窗口尺寸比例自适应（默认已开）
const float px = mainWindow.fontSize();
const float dpi = dpiScale();
```

实现要点（ImGui 1.92 动态字体图集）：换字号只改 `style.FontScaleMain`，按请求字号
即时栅格化，不重建图集、不拉伸位图；只有"换装入链 / 增删辅助字体"才重装字体集。
`rescale()` 是请求制：窗口只置标志，下一帧开头统一应用，避免在 UI 回调里销毁
本帧仍在引用的字体资源。

字号相关的宽度建议用 `SizeOverrides` 的 `Em` 字段（`fixedWEm` / `minWEm` …），
这样换字号时几何自动跟随，不需应用层重算像素。

## §8.4 局部颜色作用域

两种局部换色方式，都不影响全局主题：

```cpp
// 1) 装饰器：只影响子控件
// 在布局中声明 colored("col"_id, button("btn"_id, "绿色按钮"))。
auto& col = window["col"_id];
col.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);
col["btn"_id].label = "绿色按钮";

// 2) 控件样式覆盖：WidgetStyle 字段按需设置（样式作用域在 drawWidget 内压栈）
auto s = styleOf(widget);  // 复制已有覆盖设置
s.text = Vec4(0.9f, 0.4f, 0.4f, 1.0f);
s.background = Vec4(0.2f, 0.2f, 0.2f, 1.0f);
s.rounding = 6.0f;
setStyle(widget, s);
```

需要按"主题色槽"取色时用 `ColorSlot`（`ColorSlot::Text` / `ColorSlot::Button` …），
配 `color(ColorSlot::Text)` / `backend::GetStyleColorVec4(...)` 使用，
这样换肤后局部颜色也跟着主题走。

## 练习

1. 在页面里放 Dark/Light/Accent 三个按钮切换全局主题。
2. 用 `Colored` 做一个不受全局主题影响的局部按钮。
3. 用 `rescale()` 改字号后打印 `contentRect()`，观察布局矩形是否同步变化。
