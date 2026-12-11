# MKUI 窗口布局需求文档

**状态**　已实现（2026-12-12；实现落点与验收覆盖见文末 §9）  
**日期**　2026-12-12  
**适用范围**　`Mk::window`、`Mk::MainWindow`、`Mk::wg2` 布局与控件，以及工作台接入

## 1. 目标与现状

**窗口应当直接管理多个同级控件。一棵完整的控件树可以作为一个复合控件参与窗口布局。** 窗口测量并排列自己的直接子项，复合控件接收窗口分配的矩形，再排列自己的子项。应用可以独立挂载工具栏、编辑区和状态栏，也可以继续把已有界面整体挂载。

| 使用场景 | 用户应能完成的操作 |
|---|---|
| 窗口中只有一张表、一个图或一个自定义控件 | 一行挂载，获得整个可用内容区 |
| 多个普通控件 | 直接添加到窗口，选择横排、纵排或叠放 |
| 编辑区本身是一棵控件树 | 将编辑区作为一个子项参与伸缩，原位切换编辑区，保留兄弟控件的状态 |
| 需要内边距、固定尺寸或对齐 | 分别设置窗口四边内边距、控件尺寸和该项的对齐方式 |
| 需要自由定位 | 按坐标或边缘锚点摆放真实控件，保留点击、键盘输入和焦点；自绘图形继续使用 `Canvas` |

当前窗口保存一个中央挂载回调。帧内扣除对称边距后，框架把剩余矩形直接传给根控件。同一对象再次挂载会按地址提前返回，因此修改边距可能无效。根布局入口也没有统一求解根控件的尺寸覆盖。现有 `Button::draw` 调用后端按钮时只传标签，父布局算出的固定尺寸未必反映到按钮外观和命中区域。[窗口实现](../../imgui_mk/src/window_impl.cpp) · [控件绘制入口](../../imgui_mk/modules/widget.cppm) · [按钮实现](../../imgui_mk/modules/controls_atoms.cppm)

## 2. 布局模型

以工作台为例，窗口持有三个直接子项的挂载记录，应用持有这三个控件对象。

~~~text
工作台窗口（纵向布局，间距 8）
├── 工具栏             固定高度 48
├── 编辑区             伸缩权重 1，可原位替换
│   ├── 导航栏         由编辑区的横向布局管理
│   └── 编辑器         由编辑区的横向布局管理
└── 状态栏             固定高度 24
~~~

| 数据归属 | 应负责的内容 |
|---|---|
| 窗口 | 直接子项及顺序、布局策略、四边内边距、当前中央项 |
| 控件对象 | 自然尺寸、固定／首选／最小／最大尺寸、伸缩权重、可见性和交互状态 |
| 子项在窗口中的挂载记录 | 稳定标识、位置参数（对齐、锚点）、输入穿透设置 |
| 复合控件 | 内部子项的尺寸分配、绘制和现有组件生命周期 |

“中央项”指**可按原位置替换的直接子项**。“中央”描述替换语义，其屏幕位置由当前布局决定。工具栏、中央编辑区、状态栏依次登记后，替换中央项只改变第二项。新编辑区继承该位置的放置参数，尺寸约束与伸缩权重取自新控件自身。

## 3. SDK 接口与挂载规则

下表给出拟议接口及必须满足的行为。窗口挂载和布局操作在 `Mk::window` 中实现，`Mk::MainWindow` 提供同义转发。已有的复合界面装配入口 `setContent` 继续由 `MainWindow` 提供。

| 接口 | 行为契约 |
|---|---|
| `setLayout(strategy)` | 选用 `ColumnLayout`、`RowLayout`、`OverlayLayout` 或 `AnchorLayout`。切换策略后重新排列现有对象，保留登记顺序和控件身份 |
| `setPadding(Insets)` | 分别设置 `left/top/right/bottom`。窗口在布局前扣除一次，容器自身的内边距由该容器处理 |
| `addWidget(widget)` | 按调用顺序追加已有控件；重复添加同一对象时保留原位置和参数 |
| `addWidget(widget, placement)` | 添加并指定位置；对象已挂载时更新位置参数，保留登记顺序 |
| `setPlacement(widget, placement)` | 修改已挂载控件的放置参数并请求重新布局 |
| `removeWidget(widget)` | 解除挂载；移除中央项时一并清除中央项标记。再次移除同一对象可安全返回 |
| `setCentralWidget(widget)` | 首次设置时追加中央项，此后原位替换。重复设置同一对象只占一个位置 |
| `setCentralWidget(widget, padX, padY)` | 兼容现有对称边距写法，保留省略 `padY` 时取零的调用形式。显式边距更新窗口四边内边距，同对象重复设置也生效 |
| `setContent(composite)` | 保留现有父节点登记以及 `setup/ready` 的调用顺序，然后将 `composite.root` 设为中央项。普通 `addWidget` 只负责挂载；已装配控件可直接加入 |

**默认布局。** 默认使用纵向布局。只有一个可见子项时，整个内容区作为它的可用矩形，再应用显式尺寸与对齐；普通按钮保留自然绘制尺寸，表格等可填充控件可利用整个矩形。无参数的 `setCentralWidget(widget)` 使用窗口当前的内边距。需要在换页时重置边距的调用方显式使用 `setPadding({})`。

**重复挂载与所有权。** 挂载接口只借用地址稳定的左值。同一对象在同一窗口最多出现一次。将已挂载的普通子项设为中央项时，已有中央项则占用原中央项的位置并撤掉重复登记，尚无中央项则原地标记。跨窗口移动须先解除原挂载，再加入目标窗口。控件持有者负责在挂载期间保持对象有效。

## 4. 尺寸、对齐和自由定位

1. **内容区。** 以窗口局部坐标计算每帧的可用矩形。先扣四边内边距，所得矩形由窗口布局和帧内的 `contentRect()` 共同使用。后续绘制子项时移动光标，查询结果仍以本次布局的内容区为准。
2. **行列。** 按可见子项的登记顺序排列，只在相邻可见项之间计入间距。沿主轴复用现有 `HBox/VBox` 的测量、伸缩和尺寸覆盖规则；交叉轴支持 `Start`、`Center`、`End` 和 `Fill`。隐藏项释放其空间，禁用但可见的项保留其空间。
3. **叠放。** `OverlayLayout` 给各项同一个可用区域，分别按尺寸及对齐得到最终矩形。按登记顺序从底到顶绘制。上层交互控件优先获得重叠区域的新指针操作，装饰项可显式配置为指针穿透。
4. **锚点。** `AnchorLayout` 分别求解水平轴和垂直轴。下表中的距离均相对扣除内边距后的内容区。固定尺寸沿用 MKUI 现有布局单位，现有 `Em` 尺寸覆盖继续随字号换算。

| 轴表达式 | 几何含义 |
|---|---|
| `Axis::start(d)` | 水平距左边、垂直距上边 `d` |
| `Axis::end(d)` | 水平距右边、垂直距下边 `d` |
| `Axis::center()` | 该轴居中 |
| `Axis::between(a, b)` | 起端留 `a`、末端留 `b`，使用两端之间的跨度 |

单边锚定或居中时，优先使用该轴固定尺寸，其他情况根据首选尺寸或自然尺寸，再应用范围约束。双端锚定或显式填充时先计算可用跨度，再应用尺寸约束。固定尺寸或最大尺寸留下余量时，按该轴对齐参数定位，缺省靠起端。可用跨度最低为零。控件超过父内容区时，绘制和命中均裁剪到父边界；裁剪后面积为零的项跳过绘制和命中。

**按钮尺寸。** 显式固定或填充的轴必须影响实际控件尺寸。一个固定为 `120 × 36` 的按钮应在整个可见按钮矩形内接受点击，包括文字右侧的留白。布局分配给普通自然尺寸按钮的剩余空间应维持原有点击行为。

## 5. 调用示例

以下示例描述目标 SDK 的应用侧写法。工作台中 `editor` 可以拥有一整棵控件树；图表窗口中的 `reset` 是普通按钮。

~~~cpp
export module workbench.window_layout;
import std;
import mkui;

namespace ui = Mk::wg2;

export void mountWorkbench(Mk::MainWindow<>& win,
                           ui::StaticWidget auto& toolbar,
                           ui::StaticWidget auto& editor,
                           ui::StaticWidget auto& status) {
    win.setLayout(ui::ColumnLayout{.spacing = 8.0f});
    win.setPadding({.left = 16, .top = 12, .right = 16, .bottom = 12});

    win.addWidget(toolbar);
    ui::setStretch(editor, 1.0f);
    win.setCentralWidget(editor);
    win.addWidget(status);
}

export void mountChart(Mk::MainWindow<>& win,
                       ui::StaticWidget auto& chart,
                       ui::StaticWidget auto& reset) {
    win.setLayout(ui::AnchorLayout{});
    win.addWidget(chart, ui::Placement::fill());

    ui::setFixedSize(reset, 96, 32);
    win.addWidget(reset, ui::Placement::anchors(
        ui::Axis::end(16), ui::Axis::start(12)));
}
~~~

单个按钮右下对齐可用 `Placement::align(Align::End, Align::End)`；固定坐标 `(40, 60)` 可用 `Placement::anchors(Axis::start(40), Axis::start(60))`。同一套定位方式适用于标签、按钮、输入框以及复合控件。

## 6. 帧时序、输入与 SDK 约束

- **生效时机。** 布局开始前执行的帧回调、快捷键和监听器可以影响本帧布局。测量或绘制期间发生的新增、替换和布局策略切换，在下一次布局开始前按调用顺序提交。移除尚未绘制的项时本帧跳过它。布局或挂载发生变化应唤醒窗口，使按需渲染模式下的更新可见。
- **对象生命周期。** 控件可以在自己的点击回调中请求移除。持有者须等当前测量或绘制调用返回后才销毁对象。已移除的对象在后续提交和下一帧都不得再被解引用。
- **输入与状态。** 挂载标识独立于数组下标。替换中央项、移除前面的兄弟项或切换布局策略后，仍可见且仍挂载的输入框应保留编辑内容和焦点。点击浮在图表上的复位按钮只触发一次按钮操作，只有图表接收到起始按下时才开始拖动。
- **模块边界。** 公开接口、内部接口、实现、测试和工具均采用 C++23 命名模块，并显式使用 `import std;`。对应用提供 MKUI 自有布局类型。Dear ImGui 头文件留在需要它们的实现单元，SDK 调用方通过 `import mkui;` 使用布局能力。
- **工作台兼容。** 几何缓存启用时，移动静态标签应保持字形、颜色和裁剪正确。工作台继续通过 SDK 的字体回退接口加载日韩字体，布局改造应允许使用已安装的 SDK 独立构建工作台。

## 7. 验收条件

以下条目用于实现后的验收。数值示例使用窗口局部布局单位。

| 编号 | 操作与前提 | 通过条件 |
|---|---|---|
| A01 单控件 | 将一张表通过 `setCentralWidget(table)` 挂到窗口并调整窗口大小 | 每帧获得扣除内边距后的整个内容区，只登记一个子项 |
| A02 工作台纵排 | 原始可用高度 700，上下内边距各 12，工具栏高 48、状态栏高 24、两处间距各 8，编辑区权重 1 | 编辑区高 588。隐藏状态栏后只余一处间距，编辑区高 620 |
| A03 中央项替换 | 在工具栏与状态栏之间挂编辑区，再把另一个复合控件设为中央项 | 新控件仍为第二项，旧控件停止提交。两个兄弟项各保留一个实例和原有状态 |
| A04 边距和固定尺寸 | 同一控件先用旧重载设置对称边距 8，再设 16；另将固定 `120 × 36` 的按钮右下对齐 | 同对象边距更新在下一次布局生效。按钮右侧和底部贴合新内容边界，点击按钮文字外的内部区域也触发回调 |
| A05 行列切换与焦点 | 给输入框焦点并输入文字，移除它前面的兄弟项，再切换横排与纵排 | 输入框只登记一次，文本和键盘焦点保留，位置按新策略更新 |
| A06 锚点与缩放 | 在宽 1000、局部起点为零的内容区内，将宽 96 的按钮置于距右 16、距上 12 处，再把内容区加宽 200 | 按钮左上角由 `(888, 12)` 移到 `(1088, 12)`；使用 `between(16, 16)` 的项加宽 200 |
| A07 重叠输入 | 图表上叠放复位按钮和可穿透的装饰标签 | 点按钮仅复位一次；从装饰标签覆盖的图表区域按下并拖动，图表收到拖动 |
| A08 回调变更 | 项 A 的回调中先移除尚未绘制的 B，再添加 C；另一次由 A 请求移除自身 | B 本帧跳过，C 下一次布局出现一次。当前回调能正常返回，后续帧不再访问已移除对象 |
| A09 极小窗口 | 缩小窗口直至内边距或双端锚点耗尽可用跨度 | 可用宽高最低为零。父边界之外无可见绘制和点击响应，恢复窗口大小后控件可再次交互 |
| A10 SDK 与工作台 | 通过安装版 SDK 挂载工作台各区域，启用几何缓存，切换中、日、韩界面并调整布局 | 应用源码仅导入 MKUI 模块即可使用布局与字体回退；静态标题移动后正确绘制，已有字体回退继续生效 |
| A11 旧界面装配 | 用原有 `setContent(ui)` 挂载复合界面，再添加一个独立状态栏 | 原有父节点登记及 `setup/ready` 顺序保持；状态栏独立参与窗口布局 |

## 8. 交付顺序与代码落点

| 阶段 | 交付内容 | 主要验收项 |
|---|---|---|
| 1. 直接子项管理 | 窗口级挂载记录、稳定身份、中央项原位替换、边距更新、回调中增删和旧装配入口 | A01、A03、A08、A11 |
| 2. 行列与尺寸 | 窗口与现有容器共享行列求解，支持对齐、伸缩、显式尺寸和按钮命中 | A02、A04、A05 |
| 3. 叠放与自由定位 | 锚点求解、父区裁剪、上层命中和装饰项穿透 | A06、A07、A09 |
| 4. 工作台迁移 | 将工具栏、编辑区和状态栏分别挂到窗口，沿用编辑区内部控件树，使用安装版 SDK | A10，复核 A02、A03 |

实现可在窗口模块中将借用控件适配为对象地址及共享操作表，直接子项逐项经 `drawWidget` 提交，以复用样式、焦点与几何缓存。行列求解器可接收 `std::span`，静态容器继续使用栈数组，窗口复用自己的缓冲区。窗口内容布局策略沿用本文列出的独立名称；已有 `Mk::WindowLayout` 继续用于原生窗口位置和尺寸持久化。[窗口接口](../../imgui_mk/modules/window.cppm) · [行列求解与叠放容器](../../imgui_mk/modules/layout.cppm) · [wg2 布局教程](../../tutorials/lessons/lesson-07-layout.md)

## 9. 实施状态（2026-12-12）

### 代码落点

| 内容 | 位置 |
|---|---|
| 公开值类型（`Insets` / `Align` / `Axis` / `Placement` / 四种布局策略 / `BorrowedWidget`） | `imgui_mk/modules/layout.cppm` |
| 行列求解器改为 `std::span` 输入（静态容器与窗口共用）、单子项/交叉轴规则 | `imgui_mk/modules/layout.cppm` |
| 窗口级布局引擎（登记表、帧快照、Column/Row/Overlay/Anchor、裁剪、绘制、回调期变更） | `imgui_mk/modules/window_layout.cppm` |
| `Mk::window` / `Mk::MainWindow` 的 `setLayout/setPadding/addWidget/setPlacement/removeWidget/setCentralWidget` | `imgui_mk/modules/window.cppm`、`imgui_mk/src/window_impl.cpp` |
| 尺寸权威（显式固定/填充轴影响实际控件尺寸）与按钮点击区域 | `imgui_mk/modules/widget.cppm`、`imgui_mk/modules/controls_atoms.cppm` |
| 指针穿透所需的 `SetNextItemAllowOverlap` 后端入口 | `imgui_mk/modules/backend.cppm`、`imgui_mk/src/backend_core.cpp` |
| 可运行示例（工具栏/编辑区/状态栏 + 锚点叠放） | `examples/window_layout/main.cpp`（目标 `mkui_window_layout_demo`） |

### 验收覆盖

| 编号 | 覆盖方式 |
|---|---|
| A01 | `Wg2Layout.WindowSingleCentralGetsWholeContent` |
| A02 | `Wg2Layout.WindowColumnWorkbenchSizes`（含隐藏状态栏后的 620） |
| A03 | `Wg2Layout.WindowCentralReplacementKeepsSlot` |
| A04 | `Wg2Layout.WindowPaddingUpdateAndFixedButtonHitArea`（120×36 按钮留白内点击） |
| A05 | `Wg2Layout.WindowLayoutSwitchKeepsInputStateAndFocus` |
| A06 | `Wg2Layout.WindowAnchorPlacementTracksContentResize`（888→1088、between 加宽 200） |
| A07 | `Wg2Layout.WindowOverlayPassthroughAndTopmostInput`（复位只触发一次；覆盖区的图表收到按下） |
| A08 | `Wg2Layout.WindowMutateDuringDrawCallbacks`（B 本帧跳过、C 下一帧一次、自移除安全） |
| A09 | `Wg2Layout.WindowTinySizeClampsAndRecovers` |
| A10 | SDK 侧：`window::setFontFallbacks(FontRole, sources)` 字体回退 API + 示例工程仅 `import mkui`；工作台工程需按本文 §3 接口迁移（外部仓库） |
| A11 | `Wg2Layout.WindowCentralPlusIndependentStatusBar`；`Wg2Window.CentralWidgetTakesStaticTreeOnly` 保留 `setContent` 编译期路径 |

测试文件：`test/wg2_window_layout_test.cpp`（suite `Wg2Layout`），随 `unit_tests` 运行。

### 实现约定与限制

- **帧时序**：布局开始时取一次快照；绘制回调中的新增/替换/策略切换立即写入登记表，但本帧快照不变，
  因此 UI 从下一帧起反映变更；移除会立即打墓碑，尚未绘制的项本帧跳过（A08）。
- **身份**：直接子项以控件对象地址为稳定身份，与数组下标无关；中央项替换保留原位置的放置参数。
- **Column/Row**：主轴复用静态容器的测量、伸缩与尺寸覆盖规则；交叉轴按 `Placement` 的交叉轴表达式
  对齐（文档 §4.2 只要求交叉轴对齐，主轴锚点表达式在此两种策略下不使用）。
- **指针穿透**：`Placement::withPointerPassthrough()` 给该子项提交的 item 加 AllowOverlap 标记，
  使上层交互控件优先获得指针操作；装饰项内部若再开原生作用域（BeginChild 等）不保证穿透。
- **按钮尺寸**：控件尺寸覆盖（`setFixedSize/setPrefSize/…`）或窗口/布局显式声明的 Fill/Between 跨度
  才算“显式轴”，此时按钮按布局矩形绘制与命中；自然尺寸按钮即使拿到剩余空间也保持原绘制/点击尺寸。

