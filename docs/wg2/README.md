# Mk::wg2 控件层

> **模块化说明（2026-12）**：wg2 已迁为 C++23 命名模块 `mkui` 的分区，公开入口是
> `import std; import mkui;`。本文下文中出现的 `x.h` 文件名对应迁移前的头文件布局，
> 现在对应关系见 `docs/imgui-header-refactor.md` 与 `docs/module-migration-cookbook.md`：
>
> | 旧头文件 | 现在所在分区 |
> |---|---|
> | `core.h` | `mkui:types` |
> | `style.h` / `font.h` / `texture.h` | `mkui:style` |
> | `widget.h` / `canvas.h` / `draw_cache.h` | `mkui:widget` |
> | `static_layout.h` / `dynamic.h` / `tree.h` / `mount.h` | `mkui:layout` |
> | `basic_widgets.h` / `widgets/*.h` | `mkui:controls`（分 6 个物理分区） |
> | `events.h` / `window.h` / `mkui.h` / `Mainwindow.h` | `mkui:events` / `mkui:window` |
> | `i18n.h` / `motion.h` / `platform.h` / `string_mk/mk_string.h` | `mkui:util` |
>
> 公开接口不再出现 ImGui 类型：`ImVec2/ImVec4` → `Vec2/Vec4`，`ImFont*` → `FontHandle`，
> `ImTextureID` → `TextureHandle`，`ImGuiKey` → `Key`，`ImGuiCol` → `ColorSlot`，标志位改用
> `winflags::/tableflags::/...` 常量。

# Mk::wg2

按“纯编译期静态树 + 动态按需 opt-in”方案新增的控件层。旧的 `Mk::wg` 保持兼容。

## 原生 ImGui 适配补齐

- 数值：`InputScalar / SliderScalar / DragScalar / DragRange / VSliderScalar`，覆盖 ImGui 全部标量类型和 1–N 分量；输入支持 format/flags/callback，onChange 仅在绑定值实际变化时触发。
- 文本：`InputText` 支持 placeholder/flags/字符回调；`InputTextString` 使用原生 CallbackResize 支持任意长度 `std::string`。
- 作用域：`ComboBox / ListBoxScope / WindowMenuBar / RichTooltip` 均可承载静态子控件。
- 选择：`MultiSelectModel` 接入原生 BeginMultiSelect，`VirtualList` / `DataTable` 支持键盘、Ctrl/Shift、Ctrl+A、Clipper 和排序后选择保持。
- 状态：`itemStateOf / wasEdited / wasActivated / wasDeactivatedAfterEdit / isVisibleInClip` 提供逐帧原生 item 状态。
- 原子：`InvisibleButton / ArrowButton / TextLink / TextLinkOpenURL / TextDisabled / Bullet / ColorButton / Value`。
- 显示：`PlotHistogram`，PlotLines/PlotHistogram 支持值域/offset/overlay/stride；ImageButton 支持 UV/背景/tint。
- 表格：通用 `Table` 支持任意行内容、列 flags/宽度/显隐、斜表头、自定义表头、冻结行列和行高；TextTable/FnTable 增加 flags 与控件型单元格。
- 页签：静态 `TabBar` 是「按钮页签条 + 可见内容区」（几何全部按控件矩形算，不依赖 ImGui 原生页签栏；动态 `RuntimeTabs` 仍为原生页签）。
- 弹窗：Popup/Modal 支持 window/open flags 与模态关闭指针；新增 `contextMenuVoid`。
- 布局辅助：`Group / ClipRect / AlignTextToFramePadding / NewLine / Spacing`，以及 Selectable/Tree/Collapsing/Combo/ListBox 的原生参数。
- 颜色：ColorEdit/Picker 支持 flags，ColorPicker4 支持参考色，新增 ColorButton 与 `setColorEditOptions`。

**范围说明**：不封装 `imgui_internal.h`、旧 Columns API、后端接口、Demo/Metrics/ID Stack 调试窗口和 `LogTo*` 日志捕获；这些属于调试或底层宿主接口，应用可直接调用原生 ImGui。

## 已完成的第一阶段

- `font.h`
  - `setExtraGlyphs` / `fontGlyphRanges`：字形 = 常用汉字 + 应用用字；`MKUI_FONT_FULL_CJK=1` 用全量 CJK（重建慢）
- `core.h`
  - `FixedString` 编译期 ID：`Button<Id("save")>`
  - 控件状态 `Chrome`（`visible / enabled / stretch / size overrides / style`）：
    **内嵌**在控件里的 `ChromeSlot` 成员（`ChromeSlot chromeSlot{}`，组合而非继承），
    生命周期/拷贝/移动随控件对象；热字段内联、冷字段按需分配（`Chrome` 96B）。
    统一经 `widgetChrome()` 读取（零查表）。槽是 `StaticWidget` 协议的一部分：自定义控件必须加一行
    `ChromeSlot chromeSlot{};`，漏写直接编译不过（旧的「类型 + 地址」全局回落表已删除）。
  - `WidgetStyle`：每控件样式覆盖（文字/底色/悬停/按下/边框/圆角/边框粗细/内边距/间距/字体）
  - 布局基础类型与渲染深度保护
- `widget.h`
  - `StaticWidget` concept（完整协议，或只声明 `root` 的组合控件）
  - `drawWidget / layout`
  - `hintOf / policyOf`：尺寸/策略统一入口（无 hint/policy 时自动转发到 `root`）
  - `renderable(w)`：渲染开关（引擎 `setVisible/setVisibleFn` + 控件可选 `shouldRender()`）
  - `styleOf / setStyle / clearStyle`：所有控件通用（原子/容器/组合）的样式设置接口
  - 组合控件：有 `root` 成员或 `root()` 访问器时，hint/policy/绘制全部由框架转发；`overlays()` 返回的浮层只每帧提交（不进布局）
- `static_layout.h`
  - `VBox / HBox / Grid / Wrap / SplitH / SplitV / Overlay`
  - `at<Id("a"), Id("b")>()` 编译期字符串路径访问
  - `child<I>()`
- `dynamic.h`
  - `AnyWidget`：类型擦除包装，只有动态场景才使用
  - `RuntimeList`：渲染期安全 `add / removeAt / findById / pending / tombstone`
  - `RuntimeTabs`：动态页签容器，同样具备渲染期安全增删
  - `RuntimeGrid`：动态网格容器
- `basic_widgets.h`
  - `Label / Button / TextColored / Separator / FnWidget`
- `widgets/input.h`
  - `CheckBox / InputText / InputTextMultiline / InputInt / InputFloat / InputDouble / InputInt2 / InputFloat2`
  - `SliderF / SliderInt / SliderAngle / DragF / DragI`
  - `Combo / RadioButton / RadioGroup / ListBox`
- `widgets/display.h`
  - `ProgressBar / TextWrapped / BulletText / LabelText / Selectable`
  - `SeparatorText / Image / ImageButton / PlotLines`（Image/ImageButton 未设 `tex` 时用引擎默认纹理）
  - `Image`：圆角/边框/UV/着色/等比缩放（`fitRect` 居中）
- `mount.h`
  - `attach(root, host)`：登记 root 的父节点；窗口挂载由 `MainWindow::setContent(ui)` 一行代劳
- `tree.h`
  - `setupTree / readyTree`：Qt 式两段式控件树初始化（沿 `children` 递归，组件各自 `setup(ctx)/ready(ctx)`）
- `font.h`
  - `defaultFont()` / `monoFont()`：等宽字体 provider + 回退默认界面字体
- `texture.h`
  - `loadTextureRGBA / deleteTexture`：RGBA8 上传与删除
  - `defaultTexture()` / `textureOr(tex)`：引擎默认棋盘纹理（每窗口一份，懒创建），离线测试安全返回 0
- `widgets/decorator.h`
  - `When / ItemWidth / Indent / Colored / Tooltip`
- `widgets/container.h`
  - `SubWindow / Panel / Tab / TabBar / Collapsing`（`Tab::open` 非空时可关闭）
  - `TabBar`：按钮页签条（`Tab::title` 就是页签按钮文本）+ 当前页内容区：
    - 几何全部由容器给的 `Rect` 推出，并整体裁剪到该矩形；不走 `ImGui::BeginTabBar`
      （原生页签栏右缘取「窗口工作区右缘」，放进比窗口窄的容器——侧边导航右侧的内容列、
      卡片、网格单元、停靠面板——会跨列/压到邻居上/右侧被裁）。
    - 当前页由 `active` 决定；非当前页每帧用 `setVisible` 关掉（不参与布局/命中/绘制）。
      `Tab` 的 `Chrome.visible` 归 `TabBar` 所有：隐藏整页用 `Tab::open`，
      隐藏整个条用 `setVisible(TabBar)`。
    - 切页：`select(page)` / `active`；`Tab::flags & ImGuiTabItemFlags_SetSelected` 兼容旧写法。
      关闭：`closeRequest = 标题` 关第一个同名页签（该页有 `open` 指针时置 false）。
    - `TabItemButton` 只占条、不占内容区；`flags & ImGuiTabItemFlags_Trailing` 贴条右端。
    - `barHeight / spacing / padding` 覆盖条高 / 条与内容间距 / 按钮内边距，
      hint 与 draw 用同一份公式；`padding.y` 同时决定条高。
    - 内容超出内容区按矩形裁剪、不滚动（要滚动请把内容包 `ScrollArea`）；
      切页当帧容器高度仍来自上一帧 `hint`（立即模式），下一帧自动贴合。
    - `TabBar::flags` / `TabItemButton::flags` 的其余原生条 flags（Reorderable/Trailing 以外的
      item flags）保留字段但不再生效——静态页签不能重排，动态页签用 `RuntimeTabs`。
- `Card`：卡片容器（底色 + 圆角 + 描边 + margin/padding），应用层不用自己画背景
- `Label`：支持 `textFn` 拉取式文本与 `textColor` 主题色
- `widgets/nav.h`
  - `NavTree`：WinUI NavigationView 风格导航树（分组可展开/收起、叶子选中左侧强调条）
  - `PageHost / PageBook`：页宿主与页簿；页簿用 `HBox<NavTree, PageHost>` 组合，宽度切分交给布局容器（选中页归页簿所有）
- `widgets/composite.h`
  - `Tree / Menu / MenuBar / MenuItem / Popup / PopupModal`
  - `TextTable / FnTable`
- `widgets/dataview.h`
  - `VirtualList`：虚拟列表（ImGuiListClipper 只画可见行、单选/多选、双击/滚动定位）
  - `DataTable`：数据表格（排序表头、可拖列宽、行选中/多选、双击、虚拟滚动、数字感知排序）
- `widgets/selection.h`
  - `SelectionModel`：单选 / Ctrl 多选 / Shift 连选
- `widgets/search.h`
  - `SearchCombo`：可搜索下拉（大小写不敏感子串过滤）
- `widgets/icon.h`
  - `setIconFont / iconFont`：图标字体注册；`iconGlyph(cp)` 码点转 UTF-8；`IconText` 控件
- `widgets/contextmenu.h`
  - `contextMenu / contextMenuWindow`：item 上 / 空白处右键菜单
- `widgets/chart.h`
  - `LineChart / BarChart`：draw list 自绘图表（自动值域、网格、轴标签）
- `widgets/dock.h`
  - `DockSpace`：停靠布局（分割树 + 页签组；拖页签合并、拖叶子四边停靠、拖分隔条调比例；serialize/deserialize）
- `widgets/richtext.h`
  - `parseRichText / RichText`：轻量富文本（**加粗**、代码、可点击链接）
- `style.h`
  - `Theme::withDensity(d)`：密度系数（内边距/间距/滚动条等比缩放）
  - `Theme::tokens()`：语义色 token（bg/surface/border/text/accent/danger/warning/success）
- `i18n.h`
  - `setTranslation / tr`：key → 文本表，未命中回退 key
- `motion.h`
  - `easeOutCubic / easeInOutCubic / Motion / Transition`：缓动、帧率无关趋近、定时过渡
- 窗口关闭回调 `window::onClose(fn)` / `MainWindow::onClose(fn)`：窗口销毁前（X 按钮、requestClose、主动 close 都会走到）
  调用一次，此时 GLFW 句柄仍有效——保存布局等必须放在这里，不能放在 `run()` 之后（窗口已销毁，只能写出全 0 坏布局）。
- 窗口布局持久化加固
  - `loadWindowLayout` 把宽/高 ≤ 0（含全 0 坏文件）视为「无有效布局」；`loadLayout` 此时居中到主显示器工作区，
    首次启动位置也确定可见。
  - 保存值非法（宽/高 ≤ 0，例如窗口销毁后才保存导致的全 0）或位置不在任何显示器工作区内时，
    不再套用该位置，而是把窗口居中到主显示器工作区，避免标题栏被恢复到屏幕外点不到；
  - 校验用 `glfwGetWindowFrameSize` 把客户区位置换成整窗矩形，再要求标题栏完整落在某显示器工作区
    （水平至少可见 160px）才算可达。
- 标量控件补充（应用重写时按需使用）
  - `InputScalar / SliderScalar / DragScalar / VSliderScalar` 增加 `hideValue`：为 true 时数值文本不显示
    （ImGui format 传空串），用于「标签行 + 全宽控件」的旧式排版
  - `Theme::textLink`：TextLink 控件颜色（默认蓝，应用可设为强调色；applyTheme/pushTheme 已映射）
  - `metrics::screenContentRect()`：子窗口内容区的**屏幕**矩形（Canvas 绘制用；core.h 的 contentRect 是窗口局部坐标）
- `platform.h`（新增）：平台集成（Windows）
  - `revealInExplorer(utf8Path)`：资源管理器打开——目录直接打开，文件打开所在目录并选中；
    首选 `SHOpenFolderAndSelectItems`（进程内，不新建进程），失败兜底 `ShellExecuteW("open")`；
  - `openExternally(utf8Path)`：默认关联程序打开；
  - `utf8ToWide / pathExistsW / pathIsDirectoryW`：UTF-8 路径与 Windows API 的桥接；
  - **禁止** `CreateProcess(explorer.exe ...)`：受限会话里会 0xC0000142 弹「Application Error」。
- `canvas.h`（新增）
  - `Canvas`：ImDrawList 的封装（矩形/圆/线/文字/多色矩形/路径/裁剪/UTF-8 自动换行文本），应用层不再直接碰 ImDrawList
  - `metrics` 补充：`textSizeAt(字号, 文本)` / `time / deltaTime / mouseWheel / framerate` /
    `cursorScreenPos / setCursorScreenPos / windowHovered / mouseHoveringRect / scrollHereY / tooltip / clipboard`
  - `Hit / hitTest`：自绘控件的命中测试（替代 InvisibleButton + IsItemHovered/IsItemActive）
  - `Col / WinFlag / Key`：主题色、窗口标志、快捷键的 mkui 常量；`color / toVec4 / withAlpha / mix`
  - `windowSetSize / windowSetPos / windowAppearing / mainViewportCenter / closePopup`、`addShortcut(window, Key, ...)`
- `widgets/dragdrop.h`
  - `dragSource / dropTarget`：类型安全的拖拽源与接收目标（`payloadType<T>()` 生成负载签名）
- `widgets/dialogs.h`
  - `ConfirmDialog`：模态确认框（确定/取消回调）
  - `ToastHost`：右下角 Toast 堆叠（自动过期/淡出）
  - `Spinner`：不确定进度指示器
- `core.h` / `widget.h`
  - 焦点：`requestFocus(w)` / `hasFocus(w)`（drawWidget 消费，键盘导航已启用）
  - 指针：`Cursor` / `setCursor` / `cursorOnHover`
- `widgets/color.h`
  - `ColorEdit3 / ColorEdit4 / ColorPicker3 / ColorPicker4`
  - `CheckboxFlags`
- `widgets/file.h`
  - `FileDialog`（复用旧 `Mk::wg::FileDialog` 实现）

## 使用

```cpp
#include <imgui_mk/ui/wg2/wg2.h>
using namespace Mk::wg2;

using Root = VBox<
    Id("root"),
    HBox<Id("toolbar"), Button<Id("ok")>, Button<Id("cancel")>>,
    RuntimeList<Id("list")>
>;

Root root;
root.at<Id("toolbar"), Id("ok")>().label = "OK";
layout(root, Rect{20, 20, 800, 600});
```

### 组合面准入（新节点先过这条）

进树的节点要么**自己产生像素**，要么**改变孩子的画法/量法**（作用域控件：`Group / ClipRect / Indent / ItemWidth / When`）。
只跑代码、屏幕上什么都不变的钩子不是控件：

| 需求 | 归宿 |
|---|---|
| 全局/窗口级每帧逻辑（拉数据、计时） | `ctx.window->onFrame([this]{ ... })`，引擎在 user UI 之前分发 |
| 控件自己的每帧逻辑（动画、跟随鼠标） | 写进该控件的 `hint()` / `draw()`（`Motion` / `Transition` 就是这样） |
| 一段子树的每帧逻辑 | 组件自己的 `update()`，由宿主或 `setup(ctx)` 调用 |

> 不要为了拿一个每帧回调而在树里放空节点：它不产生像素却仍占一个布局条目（`VBox` 会为它算一段间距），
> 且 `draw` 期执行意味着本帧几何已经解算完 —— 改尺寸/可见性要晚一帧才生效。


## 事件驱动渲染与动画

窗口默认**按需出帧**：没有输入、没有动画时不出帧（空闲 CPU ≈ 0，多窗口下也不抢 vblank）。
代价是「时间驱动的动画」不会自动跑起来——必须显式声明续帧：

| 场景 | 做法 |
|---|---|
| 控件自己的动画（旋转 / 淡出） | 在 `draw()` / `hint()` 里调用 `wg2::requestFrame()`（`Spinner` / `ToastHost` 已内置） |
| 页面级动画（波形 / 仪表盘） | 在取数据的回调里调用 `wg2::requestFrame()`；相位用 `metrics::time()`，**不要用 `frameIndex()`** |
| 整窗口都在动 | `window::setContinuousRendering(true)`（退回连续出帧） |
| 异步任务完成 / 定时器到期 | `window::requestFrame()` 唤醒一次 |

`requestFrame()` 只对当前帧有效：每帧都调用才会连续出帧，动画结束不再调用即自动停帧。

## 验证

- `test/`：gtest 单测按层拆分（见 `test/README.md`）：`wg2_core` / `wg2_components_*` / `wg2_layout_*` / `wg2_loop_*` / `wg2_comm_*`，
  随 `BUILD_TESTING=ON` 编入 `unit_tests`；`ctest -R Wg2` 可按层跑（原 `wg2_smoke`、`wg2_test`、`mkui_test` 已并入该体系）
- 教程程序已移出本仓库（原 `tutorials/`）
- `apps/gallery/src/pages/page_00..page_21`：旧演示页已逐页迁移到 wg2
- `apps/gallery/src/pages/page_22..page_23`：wg2 新增演示页
- `apps/gallery/src/gallery_wg2_bridge.h`：旧 PageHost ↔ wg2 的桥接节点
- `apps/gallery/src/gallery_app.h`：菜单 / 状态栏 / 侧面板 / 弹窗已迁移到 wg2
- `apps/gallery/src/gallery_inspector.h`：Inspector 窗口 UI 已迁移到 wg2
- `wg2/style.h`：`Theme / setDefaultTheme / scaledForMonitor` 等主题工具（当前转发旧实现）
- `wg2/texture.h`：`loadTextureRGBA / deleteTexture`
- `apps/gallery/src/gallery_state.h`：状态/主题/文件对话框改用 `Mk::wg2`

- `apps/gallery/src/snippets.h`：代码片段已改为 `Mk::wg2`


## 已删除旧兼容层

- `imgui_mk/ui/wg.h`
- `imgui_mk/ui/wg_controls.h`
- `imgui_mk/ui/wg_style.h`
- `imgui_mk/ui/wg_extras.h`
- `imgui_mk/ui/wg_file.h`
- `apps/gallery/src/gallery_pagehost.h`
- 旧 wg 测试源码（`wg_test.cpp` / `windowstest16..22.cpp`）
- 旧离线冒烟与散装单测（`test/wg2_smoke.cpp`、`test/wg2_test.cpp`、`test/mkui_test.cpp`、`test/window_test.cpp`），
  内容已并入 `test/wg2_*_test.cpp` 分层单测
- 旧窗口演示程序（`test/windowstest.cpp`、`windowstest2.cpp`、`windowstest3.cpp`）

## 尚未迁移

- 旧教程配套源码 `tutorial03..12`：教程已整体移出本仓库，
  其中仍使用已移除的 `Mk::wg` 兼容层，在那边以 `find_package(mkui)` 独立构建时自动跳过