# 附录 A：API 速查表

按**模块 / 接口分区**汇总 mkui 全部常用 API。斜体为"已在前文讲解、此处仅索引"。
重构后接口以模块/分区分发（不再经过头文件）：每一行对应 `imgui_mk/modules/` 下的一个接口单元，
应用统一 `import std;` + `import mkui;`（测试再加 `import mkui_test_support;`）。

## 模块地图

| 模块 / 分区 | 接口文件 | 内容 |
|---|---|---|
| `mkui`（主接口） | `modules/mkui.cppm` | `export import` 全部分区，应用只导入它 |
| `mkui:types` | `modules/types.cppm` | 值类型、键位/色槽/标志位、控件状态槽 |
| `mkui:backend` | `modules/backend.cppm` | 唯一接触原生渲染后端的接口层（框架类型入/出） |
| `mkui:style` | `modules/style.cppm` | `Theme`、字体/纹理句柄、颜色工具 |
| `mkui:widget` | `modules/widget.cppm` | 控件协议、`drawWidget/layout`、`Canvas`、度量、命中 |
| `mkui:layout` | `modules/layout.cppm` | 静态容器、动态容器、树/挂载、原生作用域容器 |
| `mkui:controls` | `modules/controls_*.cppm` | 控件全集（原子/输入/显示/容器/复合/停靠，6 个分区） |
| `mkui:events` | `modules/events.cppm` | `EventBus` / `ThemeChanged` |
| `mkui:window` | `modules/window.cppm` | `window`、`mkui<WindowT>`、`MainWindow`、`UiContext` |
| `mkui:util` | `modules/util.cppm` | `mk::string<N>`、i18n、动效、平台集成 |

## 窗口与引擎（`mkui:window`）

| API | 说明 | 课 |
|---|---|---|
| `Mk::window(title, w, h)` | 创建窗口并自动注册；拷贝 = 共享同一 Impl | 00 |
| `window::setCentralWidget(root, padX=0, padY=0)` | 挂静态树：窗口每帧自动 `layout` | 02 |
| `window::frameIndex()` | 已渲染帧序号（1 起），动画/计数直接拉取 | 02 |
| `window::contentRect()` | 当前帧内容区矩形（窗口局部坐标，须帧内调用） | 07 |
| `window::nativeWindowHandle()` | 原生窗口句柄（`std::uintptr_t`，关闭后为 0；仅诊断） | 01 |
| `window::valid()/shouldClose()/visible()` | 建窗是否成功 / 已请求关闭 / 当前可见 | 01 |
| `window::show()/hide()/requestClose()/close()` | 显示 / 隐藏 / 请求关闭（帧内安全） / 真销毁 | 01 |
| `window::setCloseHides(bool)` | X 改为只隐藏（检查器/否决模式） | 01/09 |
| `window::mountChild(child)` | 子窗口挂父窗口：父关随关、子 X 隐藏 | 09 |
| `window::setTheme(Theme)` | 本窗口换肤（独立上下文） | 08 |
| `wg2::applyTheme(Theme)` | 把主题应用到当前绘制上下文 | 08 |
| `window::rescale(fontSize)` | 显式换字号（下一帧生效，不重建图集） | 08 |
| `window::setAutoScaleFont(bool)` | 跨屏 DPI + 窗口尺寸比例自适应 | 08 |
| `window::fontSize()` / `wg2::dpiScale()` | 当前生效字号 / 主显示器缩放 | 08 |
| `window::setFontLoader(f)` / `addAuxFont(scale, out)` | 自定义字体装入链 / 追加辅助字体 | 08/12 |
| `window::setLayout(ColumnLayout/RowLayout/OverlayLayout/AnchorLayout)` | 窗口内容区布局策略；默认纵向。切换后保留登记顺序与控件身份 | 07 |
| `window::setPadding(Insets{left,top,right,bottom})` | 四边内边距，布局前扣除一次 | 07 |
| `window::addWidget(w)` / `addWidget(w, Placement)` | 把控件直接挂到窗口（按调用顺序）；重复添加保留原位置与参数 | 07 |
| `window::setPlacement(w, Placement)` / `removeWidget(w)` | 更新放置参数 / 解除挂载（移除中央项时清除标记） | 07 |
| `window::setCentralWidget(w[, padX[, padY]])` | 中央项：首次追加、此后原位替换；带边距重载同时更新四边内边距 | 02/07 |
| `MainWindow` 同名转发 | setLayout/setPadding/addWidget/setPlacement/removeWidget/setCentralWidget | 07 |
| `wg2::ColumnLayout{.spacing}` / `RowLayout` / `OverlayLayout` / `AnchorLayout` | 窗口布局策略值类型 | 07 |
| `wg2::Placement::fill()` / `align(Align::End, Align::End)` / `anchors(Axis::end(16), Axis::start(12))` / `withPointerPassthrough()` | 子项放置：填满 / 剩余空间对齐 / 两轴锚点 / 指针穿透 | 07 |
| `wg2::Axis::start(d)` / `end(d)` / `center()` / `between(a,b)` / `fill()` | 单轴定位表达式（距离相对扣除内边距后的内容区） | 07 |
| `wg2::Insets`、`wg2::Align`、`wg2::BorrowedWidget::of(w)` | 内边距值类型、对齐枚举、窗口借用控件适配（框架内部/测试用） | 07 |
| `window::setFontFallbacks(role, sources)` / `MainWindow::setFontFallbacks(role, sources)` | 为 `FontRole::Ui` 或 `FontRole::Mono` 按顺序合并字体文件。每项包含路径和可选字体集合索引，空列表清除配置。下一次绘制前生效 | 08 |
| `window::onFrame(fn)` | 注册每帧逻辑（布局之前执行，可多个） | 02/09 |
| `window::addShortcut(key, fn, ctrl, shift, alt)` | 注册式快捷键（引擎每帧轮询） | 05 |
| `window::watchFileDialog(dlg, done)` | 异步文件对话框托管（每帧 poll） | 11 |
| `window::onClose(fn)` | 销毁前回调（保存布局等轻量动作） | 01 |
| `window::saveLayout(path)/loadLayout(path)` | 位置/尺寸/最大化持久化 | 09 |
| `window::setVsync/setFrameLimit/setContinuousRendering/requestFrame` | 渲染节流与续帧 | 02 |
| `Mk::mkui<WindowT>::run()` | 引擎循环：驱动所有同类型窗口，全关返回 | 00 |
| `Mk::mkui<WindowT>::RegistrationWindow()` | 按窗口类型的引擎单例 | 00 |
| `Mk::mkui<WindowT>::state<T>()` / `registerState<T>(sp)` | 引擎共享状态表（类型键） | 09 |
| `Mk::mkui<WindowT>::Events()/on<E>/emit<E>` | 类型化事件通道（同步派发） | 09/10 |
| `Mk::mkui<WindowT>::applyThemeAll(t)/rescaleAll(...)` | 跨窗口广播（各窗口帧内应用） | 08 |
| `Mk::MainWindow<WindowT, S>` | 便捷组件：建窗 + 挂界面 + 转发全部 API；`S` 为共享状态类型 | 00/09 |
| `MainWindow::setContent(ui)` | 一行挂载复合界面（root + 可选 setup/ready） | 09 |
| `MainWindow::state<T>()` | 取引擎共享状态 | 09 |
| `Mk::mainWindow()` / `Mk::runUi(ui)` | 进程内唯一的框架主窗口 / 一行启动 | 09 |
| `Mk::workAreaSize(fW, fH, maxW, maxH)` | 按主显示器工作区百分比算窗口尺寸 | 08 |
| `Mk::WindowLayout` + `saveWindowLayout/loadWindowLayout` | 纯数据的布局持久化（可离线测试） | 09 |
| `Mk::UiContext` | 控件树上下文：window / bus / pageTitle | 12 |

## 基础类型（`mkui:types`）

| 旧（迁移前） | 新（框架公开类型） |
|---|---|
| `ImVec2` | `Mk::wg2::Vec2`（`x/y`，带 `+ - * /`） |
| `ImVec4` | `Vec4`（`x/y/z/w`） |
| `ImU32` | `Color32`（`std::uint32_t`） |
| `ImWchar` | `Glyph`（`std::uint16_t`） |
| `ImFont*` | `FontHandle`（`.native`） |
| `ImTextureID` | `TextureHandle`（`.id`） |
| `GLFWwindow*` / `ImGuiContext*` | 不出现在公开接口；诊断用 `NativeWindowHandle`/`NativeContextHandle` |
| `ImGuiKey` / `ImGuiKey_PageDown` | `Key` / `Key::PageDown` |
| `ImGuiCol` / `ImGuiCol_Text` | `ColorSlot` / `ColorSlot::Text` |
| `ImGuiStyleVar` | `StyleVar`（float/vec2 分两个 push 入口） |
| `ImGuiCond` / `ImGuiDir` / `ImGuiMouseButton` / `ImGuiMouseCursor` | `Cond` / `Dir` / `MouseButton` / `Cursor` |
| `ImGuiDataType` | `ScalarDataType` |
| `ImGuiInputTextFlags`（类型） | `InputTextFlags`（`std::uint32_t`） |
| `ImDrawList*` | `Canvas`（`Canvas::window()`）或 `backend::NativeDrawList` |
| `ImGuiListClipper` | `ListClipper`（`begin/includeItem/step/displayStart/displayEnd`） |
| `ImGuiTextFilter` | `SearchFilter` |
| `ImGuiPayload*` | `DragDropPayload`（值类型，`operator bool`） |

标志位：`WindowFlags/ChildFlags/TabBarFlags/TabItemFlags/TableFlags/TableColumnFlags/
TreeNodeFlags/SelectableFlags/ComboFlags/PopupFlags/ColorEditFlags/InputTextFlags/
SliderFlags/DragDropFlags/MultiSelectFlags/HoveredFlags/ButtonFlags`
都是 `std::uint32_t` 别名，常量在对应命名空间：
`winflags::`、`childflags::`、`tabbarflags::`、`tabitemflags::`、`tableflags::`、
`tablecolflags::`、`treeflags::`、`selectableflags::`、`comboflags::`、`popupflags::`、
`coloreditflags::`、`inputtextflags::`、`sliderflags::`、`dragdropflags::`、
`multiselectflags::`、`hoveredflags::`、`buttonflags::`。

| 类型 | 说明 | 课 |
|---|---|---|
| `FixedString<N>` / `Id("...")` | 编译期字符串 ID；`at<Id(...)>()` 路径解析 | 03 |
| `Size{w,h}` / `Rect{x,y,w,h}` | 布局值类型（窗口局部坐标） | 07 |
| `Policy{Fixed/Minimum/Maximum/Preferred/Expanding/Ignored}` | 尺寸策略（横/纵两轴） | 07 |
| `SizeOverrides` | `fixed*/pref*/min*/max*` 像素字段 + `*Em` 字号倍数字段 | 07 |
| `WidgetStyle` | 文本/背景/悬停/激活/边框色、圆角、边框、内边距、间距、字体 | 08 |
| `ChromeSlot{Chrome chrome}` | 控件状态槽：显隐、禁用、度量缓存、几何缓存、item 快照 | 03/12 |
| `ChromeCold` | 冷字段：`visibleFn`、`size`、`style`、`parent`、`CachedGeometry` | 07 |
| `ItemState` / `SortState` / `MultiSelectIo` | item 快照 / 表格排序 / 多选请求 | 06 |
| `SelectionModel` / `MultiSelectModel` | 纯逻辑多选 / 原生多选模型 | 06 |
| `TextEditData` | 文本编辑回调上下文（仅回调期间有效） | 06 |
| `CachedGeometry` / `HintCache` | 几何缓存 / 度量缓存（框架内部，多用于自绘控件） | 12 |

## 后端入口（`mkui:backend`）

公开模块不允许 `ImGui::` 调用；需要原生能力时走 `Mk::wg2::backend::` 同名入口
（参数全部是框架类型）。常用分组：

- **上下文/帧**：`NewFrame/Render/CreateContext/DestroyContext/GetCurrentContext/SetCurrentContext/HasCurrentContext`、
  `IO()`（`keyCtrl/keyShift/keyAlt/mousePos/mouseDelta/deltaTime/framerate/...`）、
  `Style()`（`itemSpacing/windowPadding/framePadding/itemInnerSpacing/alpha/frameRounding/...`）、
  `GetTime/GetFrameCount/PollEvents/WaitEventsTimeout/SleepSeconds/Now`。
- **输入**：`IsKeyPressed(Key)/IsMouseDown/IsMouseClicked/IsMouseDoubleClicked/IsMouseHoveringRect/SetMouseCursor`。
- **文本度量**：`CalcTextSize/GetFontSize/GetFont/DefaultFont/GetTextLineHeight/GetFrameHeight`。
- **ID / item**：`PushID/PopID/GetID`、`ItemStateSnapshot/IsItemHovered/IsItemActive/IsItemEdited`、
  `SetNextItemWidth/SetKeyboardFocusHere/SetItemDefaultFocus`。
- **样式栈**：`PushStyleColor(ColorSlot, Vec4/Color32)/PopStyleColor`、
  `PushStyleVarFloat/PushStyleVarVec2/PopStyleVar`、`PushFont(FontHandle)/PopFont`。
- **绘制**：`WindowDrawList()` + `DrawRectFilled/DrawRect/DrawLine/DrawCircle`
  （或 `Canvas::window()` 的成员函数）。
- **基础内容/原子控件**：`TextUnformatted/TextColored/TextDisabled/Separator`、`Button/Checkbox/Combo`。
- **原生作用域**：`BeginDisabled/EndDisabled`、`BeginChild/EndChild`、`BeginTabBar/EndTabBar`、
  `BeginMenu/EndMenu`、`BeginPopup*/EndPopup`。
- **表格 / 拖放 / 多选**：`BeginTable/TableNextRow/TableNextColumn/TableSetupColumn/TableGetSortState`、
  `BeginDragDropSource/SetDragDropPayload/AcceptDragDropPayload`、`BeginMultiSelect/EndMultiSelect`。
- **输入控件**：`InputText/InputTextMultiline/InputScalar/SliderScalar/DragScalar`。
- **不是所有原生名字都有入口**：缺入口时在实现单元的全局模块片段里写 `ImGui::`，
  公开分区里不能出现。

## 主题 / 字体 / 纹理（`mkui:style`）

| API | 说明 | 课 |
|---|---|---|
| `Theme::dark()/light()` | 主题预设（纯值） | 08 |
| `Theme::withAccent/withRounding/withWindowPadding/withItemSpacing/withFontSize/withDensity` | 链式派生 | 08 |
| `Theme::tokens()` / `Theme::Tokens` | 语义色：bg/surface/border/text/textMuted/accent/danger/warning/success | 08 |
| `setDefaultTheme(t)` / `defaultTheme()` | 全局默认主题（**首窗创建前**设置） | 08 |
| `applyTheme(t)` | 应用到当前绘制上下文 | 08 |
| `dpiScale()` / `scaledForMonitor(t)` | 主显示器缩放 / 按 DPI 派生主题 | 08 |
| `FontScope{f}` | 字体作用域（构造压栈、析构弹栈） | 06 |
| `defaultFont()/monoFont()/setMonoFontProvider(f)` | 默认字体 / 等宽字体链 | 08 |
| `setExtraGlyphs(std::span<const Glyph>)/fontGlyphRanges()` | 追加字形范围（参数是 span，旧数组语义已改） | 08 |
| `setIconFont(f)/iconFont()/iconGlyph(cp)` | 图标字体与码点转 UTF-8 | 06 |
| `loadTextureRGBA(span,w,h)/deleteTexture(t)/defaultTexture()/textureOr(t)` | 纹理上传/释放/默认棋盘 | 06 |
| `color(Vec4)/color(ColorSlot)/toVec4(Color32)/withAlpha/mix` | 颜色工具 | 08 |

## 控件协议与布局（`mkui:widget` / `mkui:layout`）

| API | 说明 | 课 |
|---|---|---|
| `StaticWidget` concept | `hint/policy/draw` + `chromeSlot` 即满足 | 12 |
| `hintOf(w,avail)` / `policyOf(w)` / `renderable(w)` | 协议自由函数（模板可见） | 12 |
| `drawWidget(w,rect)` / `drawFlow(w)` | 在给定矩形/流式上下文绘制 | 12 |
| `layout(root,hostRect)` | 静态树根入口：measure → arrange → draw | 03/07 |
| `setFixedSize/setPrefSize/setMinSize/setMaxSize` | 尺寸覆盖快捷函数 | 07 |
| `setVisible(w,bool)/setVisibleFn(w,fn)/setEnabled(w,bool)` | 显隐（静态/拉取式）/禁用 | 05 |
| `setStretch(w,n)` / `sizeOf(w)` | 伸缩权重 / 尺寸覆盖字段 | 07 |
| `styleOf(w)/setStyle(w,WidgetStyle)/clearStyle(w)` | 控件局部样式 | 08 |
| `requestFocus(w)/hasFocus(w)` | 键盘焦点 | 05 |
| `itemStateOf(w)/wasEdited/wasActivated/wasDeactivated` | 最近一次绘制后的 item 状态 | 12 |
| `Canvas::window()` | 当前窗口绘制列表的框架画布（`rectFilled/rect/line/circle/text/path*/pushClip`） | 04/12 |
| `metrics::*` | 字号/行高/帧高/度量/光标/鼠标/剪贴板等 | 04 |
| `VBox/HBox/Grid/Wrap/Overlay` | 编译期静态容器（`spacing/marginX/marginY`） | 03/07 |
| `SplitH/SplitV` | HBox/VBox 语义别名 | 07 |
| `RuntimeList/RuntimeTabs/RuntimeGrid` | 动态容器（`add/removeAt/removeLast/clear/findById`） | 10 |
| `AnyWidget::own(unique_ptr<W>)` | 类型擦除包装（`idname` 查找键） | 10 |
| `ComboBox/ListBoxScope/WindowMenuBar/RichTooltip` | 原生 Begin/End 作用域容器（内容仍是静态树） | 06 |
| `attach(root,host)/setupTree/readyTree` | Qt 式父子接入与两段式初始化 | 12 |
| `UiContext` | 控件树上下文（`window/inspectorWindow/bus/pageTitle`） | 12 |

## 控件全集（`mkui:controls_*`）

| 分区 | 常用控件 |
|---|---|
| `controls_atoms` | `Label/Button/SmallButton/TextColored/TextDisabled/Separator/SeparatorText/InvisibleButton/ArrowButton/TextLink/Bullet/Group/ClipRect/FnWidget/Spacer/NewLine/Spacing` |
| `controls_input` | `InputText<Id,N>/InputTextString/InputTextMultiline<Id,N>/InputScalar(InputInt/InputFloat/…)/SliderScalar(SliderF/SliderInt/…)/DragScalar(DragF/DragI/…)/DragRange/VSliderScalar/SliderAngle/CheckBox/RadioButton/RadioGroup/Combo/ListBox/SearchCombo/CheckboxFlags` + 拖放/右键菜单辅助 |
| `controls_display` | `ProgressBar/TextWrapped/BulletText/LabelText/Selectable/SeparatorText/Image/ImageButton/PlotLines/PlotHistogram/Value/EllipsisLabel/ItemWidth/Indent/Offset/Colored/Tooltip/LineChart/BarChart/RichText/IconText` |
| `controls_container` | `SubWindow(Panel/ScrollArea)/Tab/TabBar(TabItemButton)/Collapsing/ChildRegion/Card/NavTree/NavNode/PageHost/PageBook/ConfirmDialog/ToastHost/Spinner/FileDialog` |
| `controls_composite` | `Tree/Menu/MenuItem/MenuBar/Popup/PopupModal/TextTable/FnTable/Table/VirtualList/DataTable/ColorEdit3/ColorEdit4/ColorPicker3/ColorPicker4/ColorButton` |
| `controls_dock` | `DockSpace`（分割树 + 页签组 + 拖拽停靠 + 序列化） |

## 事件与工具（`mkui:events` / `mkui:util`）

| API | 说明 | 课 |
|---|---|---|
| `Mk::ThemeChanged{theme}` | 换肤广播事件（`MainWindow::setTheme` 触发） | 08/09 |
| `Mk::EventBus::on<E>(fn) → EventSubscription` | 订阅（RAII 自动退订） | 09/10 |
| `Mk::EventBus::emit<E>(e)` | 同步派发（帧内安全） | 09/10 |
| `mk::string<N>` | 定容字符串（栈上、无堆分配） | 附 B |
| `tr/trStr/setTranslation(s)/clearTranslations` | i18n 文本表 | — |
| `clamp01/lerp/easeOutCubic/easeInOutCubic/Motion/Transition` | 帧率无关动效 | — |
| `revealInExplorer/openExternally/setClipboardText` | 平台集成（资源管理器/剪贴板） | — |

## 从旧接口 / 旧 API 迁移

| 旧 | 新 |
|---|---|
| `#include <imgui_mk/window.h>` / `<Mainwindow.h>` / `<imgui_mk/mkui.h>` | `import mkui;`（`imgui_mk/modules/window.cppm`） |
| `#include <imgui_mk/ui/wg2/wg2.h>` / `style.h` / `widgets/*.h` | `import mkui;`（`types/widget/layout/controls_*/style.cppm`） |
| `ImGui::Foo(a,b)` | `Mk::wg2::backend::Foo(a,b)`（或框架同名 API） |
| `ImGui::CloseCurrentPopup()` | `Mk::wg2::closePopup()` |
| `ImGui::GetWindowDrawList()->AddRectFilled(...)` | `Canvas::window().rectFilled(...)` / `backend::DrawRectFilled(backend::WindowDrawList(), ...)` |
| `window::getHandle()` | `window::nativeWindowHandle()`（`std::uintptr_t`，只作诊断） |
| `setExtraGlyphs(const ImWchar* ranges)` | `setExtraGlyphs(std::span<const Mk::wg2::Glyph>)` |
| `When<Id, Child>` | 删掉包装，子控件直接进树 + `setVisibleFn(child, predicate)` |
| `.state.size/.state.stretch/.state.enabled/.state.visible` | `sizeOf/setStretch/setEnabled/setVisible/setVisibleFn` |
| `WidgetState<>` | `ChromeSlot chromeSlot{}` |
| `Mk::wg::...` | `Mk::wg2::...`（旧 wg 兼容层已移除） |

## 全局设计契约（贯穿全书）

1. **状态外置**：控件绑指针/引用，存活期覆盖 `run()`（第 02 课）。
2. **items 长期存活**：`Combo/ListBox/RadioGroup` 的 `const char* const*` 数组
   必须是 static/全局/长期存活（第 06 课）。
3. **回调里只说"想关"**，引擎来真关（第 01 课）。
4. **setDefaultTheme 在首窗创建前**（第 08 课）。
5. **树在 `run()` 外组装一次、长期存活**：每帧只 `layout`（第 03 课）。
6. **控件树用引用语义**：控件对象位置即身份，含 `ChromeSlot` 状态；
   静态树不要拷贝/移动来"换位置"（第 12 课）。
7. **测试代码不开 DPI/自适应**：离线夹具固定字号与显示尺寸，保证确定性（第 08 课）。
8. **公开接口不出现原生类型**：需要原生能力时走 `backend::` 或实现单元；
   应用代码里出现 `ImGui::` 就是迁移没做完（第 04/12 课）。
