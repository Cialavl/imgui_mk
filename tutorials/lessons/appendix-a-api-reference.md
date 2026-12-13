# 附录 A　API 速查表

应用通过 `import std;` 和 `import mkui;` 使用框架。下面的文件路径相对源码目录 `imgui_mk/`。SDK 使用者可以在 `share/mkui/modules/` 查阅模块接口。

## 模块地图

| 模块 / 分区 | 接口文件 | 内容 |
|---|---|---|
| `mkui`（主接口） | `modules/mkui.cppm` | `export import` 全部分区，应用只导入它 |
| `mkui:types` | `modules/types.cppm` | 值类型、键位/色槽/标志位、控件状态槽 |
| `mkui:backend` | `modules/backend.cppm` | 唯一接触原生渲染后端的接口层（框架类型入/出） |
| `mkui:style` | `modules/style.cppm` | `Theme`、字体/纹理句柄、颜色工具 |
| `mkui:widget` | `modules/widget.cppm` | 控件协议、`drawWidget/layout`、`Canvas`、度量、命中 |
| `mkui:layout` | `modules/layout.cppm` | 静态容器、动态容器、树/挂载、原生作用域容器 |
| `mkui:builder` | `modules/builder.cppm` | `Mk::ui`、布局描述、页面、组件和资源借用 |
| `mkui:window_layout` | `modules/window_layout.cppm` | 直接内容项、位置、行列布局与叠放 |
| `mkui:controls` | `modules/controls_*.cppm` | 控件全集（原子/输入/显示/容器/复合/停靠，6 个分区） |
| `mkui:events` | `modules/events.cppm` | `EventBus` / `ThemeChanged` |
| `mkui:engine` | `modules/engine.cppm` | `engine()`、`WindowHandle`、`Sender<M>` |
| `mkui:window` | `modules/window.cppm` | `window`、`WindowId`、`UiPoster` |
| `mkui:util` | `modules/util.cppm` | `mk::string<N>`、i18n、动效、平台集成 |

## 窗口与引擎

| 操作 | 公开接口 | 课程 |
|---|---|---|
| 创建根窗口 | `Mk::engine().create<T>(title, width, height)`，由 `T(Mk::window&)` 配置界面 | 00 |
| 管理生命周期 | `show()`、`hide()`、`requestClose()`、`onCloseRequest`、`onClosing` | 01 |
| 注册逐帧逻辑 | `win.onFrame(fn)`、`requestFrame()`、`setContinuousRendering(bool)` | 02 |
| 挂载和替换 | `win.mountLayout(spec[, placement])` 返回 `View`。用 `view.slot()` 调用 `replaceLayout`、`removeLayout` 和 `setPlacement` | 03 |
| 调整字体和主题 | `setTheme`、`rescale`、`setAutoScaleFont` | 08 |
| 创建子窗口 | `parent.createChild<T>(title, placement)`，使用 `Mk::Embedded` 或 `Mk::Floating` | 09 |
| 检查窗口身份 | `handle.id()`、`handle.get()`、`handle.getWindow()`、`engine().getWindow(id)` | 09 |
| 跨线程消息 | 在 UI 线程取得 `handle.endpoint<Message>()` 后由工作线程调用 `post` | 09 |
| 持久化 | 窗口矩形用 `saveLayout` 和 `loadLayout`。整树用 `setLayoutKey`、`saveWorkspace` 和 `restoreWorkspace` | 09 |
| 事件循环 | `Mk::engine().run()`，全局退出用 `Mk::engine().quit()` | 00 |

## 布局与视图

以下操作使用 `using namespace Mk::ui;`。完整示例见[第 03 课](lesson-03-oop-widget-tree.md)。

| 操作 | 写法 |
|---|---|
| 组合布局 | `column("root"_id).children(label("title"_id, "标题"), button("ok"_id, "确定"))` |
| 声明视图 | 在区域的 `layout()` 定义之后声明 `using View = decltype(layout())::View;` |
| 挂载 | 在初始化列表中写 `window(w.mountLayout(FormUI::layout()))`，成员类型为 `FormUI::View` |
| 读写控件 | `window["title"_id].text = "完成";`，嵌套布局逐层写下标。单独挂载的根用 `window.root()` |
| 跨回调引用 | `auto weak = window["title"_id].weak();`，使用前检查 `weak.get()` |
| 借用资源 | 在描述中使用 `.borrow(model)`，在控件上使用 `resource()` 和 `rebind(other)` |
| 更新布局 | `slot()` 标识位置。替换后使用返回的新视图，旧视图的 `valid()` 为假 |

## 基础类型（`mkui:types`）

| 后端类型 | 框架公开类型 |
|---|---|
| `ImVec2` | `Mk::wg2::Vec2`（`x/y`，带 `+ - * /`） |
| `ImVec4` | `Vec4`（`x/y/z/w`） |
| `ImU32` | `Color32`（`std::uint32_t`） |
| `ImWchar` | `Glyph`（`std::uint16_t`） |
| `ImFont*` | `FontHandle`（`.native`） |
| `ImTextureID` | `TextureHandle`（`.id`） |
| 原生窗口和上下文指针 | 不出现在公开接口；诊断用 `NativeWindowHandle`/`NativeContextHandle` |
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
| `"name"_id` | `window["toolbar"_id]["save"_id]` 逐层检查编译期路径 | 03 |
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
| `setStretch(w,n)` / `sizeOf(w)` / `setSizeOverrides(w, size)` | 伸缩权重、只读尺寸和整份尺寸覆盖 | 07 |
| `styleOf(w)/setStyle(w,WidgetStyle)/clearStyle(w)` | 只读局部样式、替换及清除 | 08 |
| `property.get()` / `property = value` | 只读访问和受控赋值，挂载后按影响请求刷新 | 04 |
| `setResource(w, ptr)` | 换绑借用资源并通知控件 | 04 |
| `requestFocus(w)/hasFocus(w)` | 键盘焦点 | 05 |
| `itemStateOf(w)/wasEdited/wasActivated/wasDeactivated` | 最近一次绘制后的 item 状态 | 12 |
| `Canvas::window()` | 当前窗口绘制列表的框架画布（`rectFilled/rect/line/circle/text/path*/pushClip`） | 04/12 |
| `metrics::*` | 字号/行高/帧高/度量/光标/鼠标/剪贴板等 | 04 |
| `VBox/HBox/Grid/Wrap/Overlay` | 编译期静态容器（`spacing/marginX/marginY`） | 03/07 |
| `SplitH/SplitV` | HBox/VBox 语义别名 | 07 |
| `RuntimeList/RuntimeTabs/RuntimeGrid` | 动态容器（`add/removeAt/removeLast/clear/findById`） | 10 |
| `AnyWidget::own(unique_ptr<W>)` | 类型擦除包装（`idname` 查找键） | 10 |
| `ComboBox/ListBoxScope/WindowMenuBar/RichTooltip` | 原生 Begin/End 作用域容器（内容仍是静态树） | 06 |
| `visitChildren(visitor)` | 向引擎公开复合组件子树 | 12 |
| `PageBook<Id, Footer, R, Catalog>` / `PageGroup<Title, Entries...>` | 静态目录自动装配，动态页用 `addPage`、`removePage`、`clearPages` 管理，卸载时释放回调 | 01 |
| `nodeOf(widget)` | 查询已挂载节点、父节点、所属窗口和根窗口 | 12 |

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
| `Mk::ThemeChanged{theme}` | 由应用发送的主题事件 | 08/09 |
| `Mk::EventBus::on<E>(fn) → EventSubscription` | 订阅（RAII 自动退订） | 09/10 |
| `Mk::EventBus::emit<E>(e)` | 同步派发（帧内安全） | 09/10 |
| `mk::string<N>` | 定容字符串（栈上、无堆分配） | 附 B |
| `tr/trStr/setTranslation(s)/clearTranslations` | i18n 文本表 | — |
| `clamp01/lerp/easeOutCubic/easeInOutCubic/Motion/Transition` | 帧率无关动效 | — |
| `revealInExplorer/openExternally/setClipboardText` | 平台集成（资源管理器/剪贴板） | — |

## 生命周期约定

1. 窗口持有控件树，屏幕保存成员视图。模型、数组和其他借用对象的寿命必须覆盖使用它们的控件和回调。
2. 窗口可在运行期间创建。布局在挂载时装配一次，正常绘制时复用。关闭或替换内容后，旧节点引用立即失效。
3. 对单个节点的延迟访问使用 `weak()`，跨窗口和后台任务传递消息。后台线程不使用控件、窗口指针或 `View`。
4. 回调通过 `requestClose()` 发出关闭请求。需要读取最后的窗口状态时登记 `onClosing`。
5. 在首窗创建前设置应用默认主题。离线夹具使用固定显示尺寸与字号，实机 DPI 另行检查。
6. 自定义控件公开框架类型。原生 API 的调用留在后端实现单元。
