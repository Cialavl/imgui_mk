# mkvoc 接入 MKUI 布局与窗口缩放能力的反馈报告（2026-12-16）

**提交方**　声匠工作台（mkvoc）　　**接收方**　MKUI　　**日期**　2026-12-16

**报告性质**　对 mkvoc 最近一次 UI 修改的只读代码审查，以及接入 MKUI 新能力后向库方提交的反馈。**本报告未编译、未运行任何程序或测试，未复现真实界面。** 下文区分“源码核实”“按源码与主题默认值推算”“仓库记录里已有的运行结果”。推算项的界面后果仍需运行确认。

## 1. 摘要

mkvoc 在 `13a2224` 中接入 `responsiveSplit`、`setShrinkPriority`、`requireFullText`、`onLayoutIssue`、`setScalePolicy` 和 `setMinimumClientSize`，并移除了标题按钮固定宽度、手写分栏和 Win32 窗口过程注入。静态审查认为方向正确：库负责方向、分配、裁剪、命中和诊断，应用负责密度与业务策略，边界基本对齐；未发现这些接口被违背契约地调用，也未发现 MKUI 侧的确定性缺陷。

接入过程中暴露出四个值得库方在文档、诊断或示例层补强的地方：

| 编号 | 类型 | 摘要 |
|---|---|---|
| MKUI-F1 | 契约说明 / 诊断增强 | 默认 `Preferred` 的最小值是 0 而非自然 hint；行列会把子项静默压到自然高度以下，`mainAxisDeficit()` 只在可缩容量耗尽后才报告。按钮行在副轴被压扁时没有任何 `LayoutIssue`。 |
| MKUI-F2 | 诊断能力 | 自绘节点的 `reportLayoutItem` 只能上报一个主体/命中矩形，Canvas 文本、多个子块、文本截断与相互重叠都不可见；mkvoc 的自绘修正只能靠截图确认。 |
| MKUI-F3 | 使用配方 / 易用性 | `responsiveSplit` 只按调用时的状态测量；应用按分配后的高度切换密度时，需要先应用密度再重新测高。当前文档示例没有展示这一步，mkvoc 于是退回 em 魔法数，并在输出页产生了高度空档。 |
| MKUI-F4 | 文档 / 语义提示 | `requireFullText` 只影响诊断、不约束求解或绘制；`setSizeOverrides` 整体替换而非合并；`Window<T>` 构造期同步执行 `init()`，子窗复制父策略的时机较隐蔽。 |

mkvoc 侧有三项需要自行修复或补验收，不建议 MKUI 为它们改变既有行为：输出页完整详情的高度阈值与真实自然高度不匹配（VOC-A1）；音色库合并标题被 `SectionTitle` 的固定 240 px hint 截断（VOC-A2）；应用自检的断言存在祖先容器、自绘内容和测量独立性的盲区（VOC-A3），另有一处未来可能踩到的覆盖写入顺序问题（VOC-A4）。

## 2. 审查对象与快照

| 对象 | 快照 | 说明 |
|---|---|---|
| mkvoc 被审查改动 | `13a2224`（2026-12-16 16:10:27 +0800） | “接入响应式分栏与窗口约束，修复窄窗音色布局并扩展缩放回归”。其后 `17548d9` 只新增审查报告；`e0aecb0` 以取消 tvlib 的 SDK 导出及后端、训练发布修复为主，在 GUI 目录只触及下方所列的非本次范围文件。 |
| mkvoc 报告时 HEAD | `e0aecb0` | `git diff --name-status 13a2224..HEAD -- code/app/gui` 在 GUI 目录只列出 `pages/rvc/model_tools/view.cpp`（4 行，非本次范围）。本报告引用的页面、窗口、平台与 GUI 自检文件均与 `13a2224` 相同。 |
| MKUI 文档 | [布局与窗口缩放需求报告](mkui-layout-requirements.md)、[设计文档第 7 节](mkui-design.md#layout) | 需求报告当前状态“R1–R6 已实现，真实混合 DPI 双屏待验收”；第 5 节为 MKUI 已有验收记录，本报告未复跑。 |
| MKUI 实际链接源码 | `imgui_mk/build/sdk`（`mkvoc/build/release/CMakeCache.txt` 中 `MKUI_ROOT`） | 安装的 `layout.cppm`、`types.cppm`、`widget.cppm`、`window.cppm`、`engine.cppm`、`controls_container.cppm`、`controls_atoms.cppm` 与 `imgui_mk/imgui_mk/modules` 当前工作区逐文件 SHA-256 一致。工作区另有未提交改动，本报告以实际安装 SDK 的模块源码为准。 |

证据用法：源码行号用于复查行为；界面可见后果（按钮变矮、标题省略）属于推算，未运行证实；`deployment.gui`、434 帧、161 项库回归等运行数据均为 mkvoc / MKUI 文档中的既有记录，不是本报告的复测结果。

## 3. 对 MKUI 的反馈与建议

### MKUI-F1　默认 `Preferred` 的“可缩到零”与副轴静默压缩需要更醒目的契约和诊断

**源码核实**

- [types.cppm:396–400](../imgui_mk/modules/types.cppm#L396-L400)：`Preferred` 的 `canShrink` 为真。
- [layout.cppm:120–144](../imgui_mk/modules/layout.cppm#L120-L144)：`LayoutItem` 默认 `mn = 0`，只有显式最小尺寸或固定尺寸才抬高下界；`shrinkPriority` 只管先缩哪个优先级组，`canShrink` 才决定是否可缩。
- [layout.cppm:183–219](../imgui_mk/modules/layout.cppm#L183-L219)：欠量先由最高优先级的可缩项按容量 `out[i] - mn` 同比例吸收；只有所有可缩容量耗尽后的剩余才由 `solveRow` 返回为缺口。`mn == 0` 的 `Preferred` 行会一路缩到 0，不产生 `MinimumExceeded`。
- [controls_atoms.cppm:98–124](../imgui_mk/modules/controls_atoms.cppm#L98-L124)：`Button::hint` 给出自然宽高，但绘制时取 `min(r.w, natural.w)` / `min(r.h, natural.h)`；分到比自然尺寸更小的矩形时，提交矩形和命中矩形也随之变小且仍落在分配区内。
- [widget_support.cpp:187–210](../imgui_mk/src/widget_support.cpp#L187-L210)：`Overflow` 比较的是提交矩形与分配矩形，`TextTruncated` 只对显式设置 `requireFullText` 且存在测量值的节点计算；按钮被压矮后提交矩形自身变小，因此既不报 `Overflow`，未标 `requireFullText` 时也不报 `TextTruncated`。

**接入中的观察**：mkvoc 输出页的 `resEngine/resRate/resWhere`（`InfoRow`，`policy()` 返回默认 `{}`）与 `resPath` 在纵排中都是默认 `Preferred`。当预览卡高度不足时，纵排会按比例压缩它们和按钮行；按钮行再在 HBox 把变小的 `innerH` 传给按钮，最后按钮以小于自然高度的尺寸提交。整个链条没有库级问题，但开发者只关注 `MinimumExceeded` 时会误以为“没有缺口就是没挤压”。

**建议**

1. 在设计文档 7.1 / 7.4 或控件编写指南中明确区分“自然 hint”“最小尺寸”“不可缩策略”：默认 `Preferred` 的自然 hint 不是保底；要求整行/整按钮保持自然高度时，需显式 `fixedH`/`minHEm`，或为非可缩项使用 `Policy` 的 `Minimum`/`Fixed` 语义。可在“空间不足时的分配”示例中同时给出横向和纵向被压缩时会发生什么。
2. 诊断可选增加“自然尺寸被压缩”的提示：例如 `LayoutRecord.measured` 已保存过测量值，当 `Button`/`Field` 的提交或分配尺寸小于测量尺寸时给出区别于 `Overflow` 的记录；或提供开关让 `requireFullText` 同样检查高度。至少应在 `onLayoutIssue` 文档中说明现有四类 `LayoutIssue` 不覆盖这种“内部压缩”，免得接入方把“无 issue”当成“无视觉回归”。
3. 在库内补一个纵排 + 按钮行的回归样例：固定行、`Preferred` 信息行与按钮行处于自然高度不足的中间高度。无论最终选择“报告缺口”还是“明确允许压缩”，把契约写成测试，比只测零宽、零高和主轴越界更能防止接入方误判。

### MKUI-F2　自绘区域的诊断粒度不足，R2 在真实业务页里只能覆盖原生按钮

**源码核实**

- [widget.cppm:74–80](../imgui_mk/modules/widget.cppm#L74-L80)：`reportLayoutItem(submitted, hit)` 只能为当前节点设置一对矩形，重复调用是覆盖。
- [controls_container.cppm:747–778](../imgui_mk/modules/controls_container.cppm#L747-L778)：`ChildRegion` 的 hint 只取决于分配尺寸或显式 `height`，自身没有子节点，内容全部由 `body` 自绘；其诊断节点是单个 `Custom` 记录。
- [widget_support.cpp:187–210](../imgui_mk/src/widget_support.cpp#L187-L210)：只有 `Button`/`Field` 自动读取提交矩形与命中矩形，`Text` 读取提交矩形；`Custom` 节点未主动上报时 `submitted`/`hit` 保持空。Canvas 文本不进记录，也不参与 `TextTruncated` 或兄弟 `HitConflict`。

**接入中的观察**：mkvoc 在 `code/app/gui` 内使用 `reportLayoutItem` 的次数为 0。音色库列表行、角色筛选 chips、波形、声音克隆页 `voiceBody` 都是真实交互或信息主体，却只有分配/裁剪框可见。本次 `13a2224` 对自绘文本的两处修正（列表行给状态徽章留宽、声音克隆 chips 用 `fit_text` 预留内边距）都没有自动断言；自检只能验证 `voiceBody->clip.h >= 4.82em`、`libList->clip.h >= 3.6em` 这类容器条件，文字是否互相覆盖、是否被截断仍靠人工看截图。这也让 R2 “用自绘项主动上报定位越界”的能力只在库内示例里被验证。

**建议**

1. 扩展自绘上报模型：允许一个 `Custom` 节点上报多条子项（稳定局部名称 + 主体矩形 + 可选命中矩形 + 可选文本/规定宽度），库对每条子项检查越界、同层冲突和祖先裁剪；或在 `Canvas::text`/`textClipped` 路径提供可订阅的诊断回调，让应用自绘文本也能得到截断证据。
2. 若暂不扩展 API，至少提供一份“自绘控件如何接入布局诊断”的推荐做法和样例，说明单矩形上报适合什么场景、多块内容应由应用如何自行分解，以及 `reportLayoutItem` 在几何缓存回放（`replayed`）期间是否被调用、调用方应如何处理。
3. 把 `LayoutRecord` 中的 `role`、是否自报、以及“自绘内容未知”纳入文档示例的验收解读：让接入方知道只有 `submitted` 非空且角色受检时才存在自动越界结论。

### MKUI-F3　响应式分栏之后缺一步“按分配宽度重新测高”的明确配方，容易退回 em 魔法数

**源码核实**：[layout.cppm:596–631](../imgui_mk/modules/layout.cppm#L596-L631) 中 `responsiveSplit` 只求解方向与两矩形，返回的 `firstHint/secondHint` 是调用当时以 `{x.w, 0}`、`{y.w, 0}` 调 `hintOf` 的结果；`deficit` 显式说明只是“显式下限仍放不下”的差额。这些行为本身正确，也符合 R4“库只测量与分配，应用独立判断详情密度”。

**接入中的观察**：mkvoc 在两个页面都是先调用 `responsiveSplit`，之后才设置本帧的显隐（`resEngine` 等、`libText/libBottom`）以及紧凑模式的 `fixedH/minHEm/shrinkPriority` 和边距调整。因此返回值里的 `secondHint` 反映的是切换密度之前的状态，不能直接拿来判断“切换到完整详情是否装得下”；应用实际用 `split.second.h < fs*26.5f`、`< fs*23f`、`>= fs*19f` 等硬编码 em 阈值代替了测高。音色库的阈值与紧凑模式最小高度基本对得上，而输出页的 26.5em 对完整详情而言偏低，导致 VOC-A1 的中间空档。

**建议**

1. 在 7.1 或 R4 的接入说明中增加“按密度测高”的标准两步写法：先用 `responsiveSplit` 决定方向；按候选密度配置显隐和尺寸覆盖后，在分配宽度上测量自然内容高度（如 `hintOf(card, {split.second.w, 0}).h` 或对内容列测量），再决定采用哪种密度。并说明为何 `secondHint` 不能同时承担这一步、测量应在何时进行。
2. 可考虑提供可选辅助接口，例如按指定宽度测量自然高度的 `measureAtWidth(widget, width)`，或让 `SplitOptions`/示例接受候选密度；若不想扩大 API，至少在 `examples/window_layout` 或教程中放一个完整的两遍流程，避免各应用自行造阈值。
3. 若应用确实传入 `firstMinimum/secondMinimum`，建议在文档提示：方向已满足不代表所选密度内容装得下；`deficit` 只对这些下限负责，内容高度需要应用二次确认。

### MKUI-F4　`requireFullText`、覆盖写入与策略继承的语义提示

- **`requireFullText` 只用于诊断。** [types.cppm:415–416](../imgui_mk/modules/types.cppm#L415-L416) 的注释与 [widget_support.cpp:200–205](../imgui_mk/src/widget_support.cpp#L200-L205) 的实现都表明它不改变 `makeLayoutItemCore`、求解或绘制。mkvoc 的标题栏按钮当前能保持完整，是因为 `firstMinimum` 留了足够宽度、且标题 `shrinkPriority = 1` 先吸收了欠量，并非 `requireFullText` 的功劳。建议在设计文档示例旁再加一句“它不阻止压缩，只让订阅诊断报告截断；需要硬保证请设最小尺寸或把按钮加入不可缩策略”。若后续考虑提供真正“必读/不可截断”的约束，可与普通诊断标记在命名上区分。
- **`setSizeOverrides` 是整体替换。** [widget.cppm:495–509](../imgui_mk/modules/widget.cppm#L495-L509) 仅在整套 `SizeOverrides` 不同时写入。mkvoc 在 `apply_secondary_style` 后用 `setSizeOverrides(button, {.requireFullText = true})`，当前主题样式未设置 `padding`，`apply_button_style` 提前返回，所以暂未丢尺寸；一旦样式带 padding，就会清掉刚算出的 `fixedW/fixedH`。这属于应用写法问题，但容易在接入时复发；建议文档强调用读回后修改的方式，或提供 `setRequireFullText` 之类的原位修改便捷函数。这一点也影响 `setShrinkPriority` 的用法：库内实现已正确读回旧值，应用手写 `setSizeOverrides` 时容易遗漏。
- **`Window<T>` 构造期同步执行 `init()`。** [engine.cppm:212–223](../imgui_mk/modules/engine.cppm#L212-L223) 在 `open()` 中装配并调用 `screen.init()`。mkvoc 标注窗因此在构造后复制主窗 `scalePolicy()` 能生效；但“打开时继承一次、父窗之后修改不会自动传播”是应用层当前行为，库本身没有父子策略继承承诺。建议在多窗口教程或 R5 说明中把该时序和传播边界写清，避免其他接入方把 `setScalePolicy` 当作可自动继承的窗口属性。

### R1–R6 接入情况速览

| 需求 | mkvoc 的接入与静态结论 | MKUI 侧待补/备注 |
|---|---|---|
| R1 分配边界与命中 | 普通按钮、输入框等原生控件依赖库的裁剪与命中；不再在应用层重画按钮尺寸。本次审查未发现原生控件故意越过分配区的代码。VOC-A1 的按钮变矮是分配尺寸本身不足，不是 R1 越界复发。 | 见 MKUI-F1 的纵向/副轴压缩说明。 |
| R2 布局诊断 | `gui_checks.cpp` 在缩放回归期间持有窗口令牌订阅，复制每帧 `LayoutFrame` 并检查关键原生按钮；与 `onLayoutIssue` 生命周期一致。未订阅的普通运行时无诊断遍历。 | 自绘区不可见，见 MKUI-F2；应用断言盲区见 VOC-A3。 |
| R3 收缩顺序与缺口 | 音色库标题 `setShrinkPriority(..., 1)`，紧凑详情波形 `minHEm 1.6 / prefHEm 4.2 / shrinkPriority 1`；输出页标题优先、波形 `minHEm 1.5 / maxHEm 7 / prefHEm 7 / priority 1`；`InfoRow` 等未设最小高度。 | 顺序收缩符合接口语义；`requireFullText` 非硬约束见 MKUI-F4；默认可缩到零见 MKUI-F1。 |
| R4 响应式分栏 | 输出页、音色库都改用 `responsiveSplit`，传入两栏最小宽度、间距、横/纵分割比例，再分别 `layout` 到 `split.first/second`；子树保持同一批控件。 | 密度阈值硬编码，见 MKUI-F3、VOC-A1/A2。 |
| R5 DPI / 用户缩放 | 主窗 `setScalePolicy({.designFontSize = 16, .userScale = cfg.font_scale})`，缺省即 `followDpi = true, scaleWithWindow = false`；标注窗 init 设为默认策略，构造后复制父窗显式策略。拖动只改客户区。 | 库模拟 DPI 回归记录通过；真实混合 DPI 双屏仍跳过。mkvoc 仅复制一次策略，应用自检未覆盖标注窗在非 100% 用户缩放下的继承，见 VOC-A3。 |
| R6 最小客户区 | 删除 Win32 `WM_GETMINMAXINFO/WM_WINDOWPOSCHANGING` 子类化；`sync_client_minimum` 以 `fontSize()/24` 将 800×720 换算为物理像素并 `ceil`，变化时调用 `setMinimumClientSize`；GUI 自检查询 `clientSizeLimits()`、`WM_GETMINMAXINFO` 与低尺寸 `SetWindowPos`。 | 静态未发现库侧问题；R6 的应用验收记录为既有运行结果，本报告未复跑。 |

## 4. mkvoc 侧待处理事项（供 MKUI 区分责任）

### VOC-A1　输出页完整详情的高度阈值偏低，中间高度会静默压缩详情与操作按钮

**位置**：[pages_results.cpp:524–536](../../mkvoc/code/app/gui/pages/outputs/pages_results.cpp#L524-L536) 决定 `compact = split.second.h < fs * 26.5f`；[pages_results.cpp:592–612](../../mkvoc/code/app/gui/pages/outputs/pages_results.cpp#L592-L612) 非紧凑分支保留全部详情行和默认边距；控件树见 [page_results.ixx:28–67](../../mkvoc/code/app/gui/pages/outputs/page_results.ixx#L28-L67)，卡片/信息行样式见 [components_api.ixx:43–53](../../mkvoc/code/app/gui/components/components_api.ixx#L43-L53)、[components_api.ixx:173–180](../../mkvoc/code/app/gui/components/components_api.ixx#L173-L180)。

**推算过程（未实测）**：当前主题默认 `FramePadding.y = 0.16 × 字号`、`WindowPadding = 0.40 × 字号`（[style.cpp:34–40](../imgui_mk/src/style.cpp#L34-L40)），按非紧凑、选中记录时计算预览卡所需高度：

| 高度组成 | 估算 | 依据 |
|---|---|---|
| 卡片上下内边距 | 1.52em | `style_card` 的 `paddingY = 0.76 × fs` 两侧 |
| `previewCol` 上下默认外边距 | 0.80em | 非紧凑分支设为 `-1`，解析为 `WindowPadding.y` 两侧 |
| `previewBody` 上下默认外边距 | 0.80em | 同上 |
| 固定子项 `resName/resMeta/resWave/resPlayer` | 2.60 + 1.50 + 7.00 + 1.90 = 13.00em | `fixedHEm` 覆盖 |
| 可见子项之间 9 个间距 | 4.95em | `previewBody.spacing = 0.55 × fs` |
| `resActions` 行自然高度 | ≈ 2.12em | 按钮自然高度约 `GetFrameHeight() = 1.32em` + HBox 默认上下外边距 0.8em |
| `resEngine/resRate/resWhere` | 3 × 1.95 = 5.85em | `InfoRow::hint` 返回 `fs × 1.95` |
| `resPath` 标签 | ≈ 1.00em | 单行文本自然高度 |
| **完整详情自然高度** | **≈ 30em** | 合计 |

在 26.5em 临界点，扣除卡片内边距、两道默认边距、固定行与间距后只剩约 `26.5 − 3.12 − 13.00 − 4.95 = 5.43em` 给动作行、三个信息行和路径；它们的自然高度合计约 8.97em，被同比例压缩约 40%。动作行外框约由 2.12em 降到 1.28em，扣除自身 0.8em 上下边距后按钮实际只有约 0.48em 高（24px 字号下约 11.5px）。接近 30em 之前都会程度不等地偏矮。因为这些都是默认可缩到零的 `Preferred`，库不会报 `MinimumExceeded`；自检又只要求 `hit` 至少 1px，所以通过现有断言不等于视觉正常。

**建议修复**：不要把旧窗口阈值 `r.h < 26.5em` 直接沿用为卡片高度阈值。按 MKUI-F3 的两步法在本帧显隐/覆盖生效后按分配宽度测量完整详情所需高度，低于所需高度即切换紧凑；同时给动作行、信息行、路径、按钮设置明确的最小高度或不可缩策略，让空间仍不足时由缺口报告触发进一步降级，而不是静默压扁。回归增加宽屏中间高度（如固定宽度 1600、高度从 720 到 960 逐档扫过，定位预览卡分配高度 26.5–30em 的区间），断言关键按钮提交高度不小于自然/最小高度、`previewBody` 及其祖先无缺口。

### VOC-A2　音色库合并标题会被 `SectionTitle` 的固定 240 px hint 截断

**位置**：[pages_library.cpp:340–351](../../mkvoc/code/app/gui/pages/longcat/voice_library/pages_library.cpp#L340-L351) 在 `singleTitle = split.first.h < fs * 12.5f` 时把 `lib_subtitle` 拼进 `title.title` 并清空 `subtitle`；[components_api.ixx:64–81](../../mkvoc/code/app/gui/components/components_api.ixx#L64-L81) 中 `SectionTitle::hint` 在 `avail.w <= 0` 时固定返回 240 px；[widgets.cpp:596–605](../../mkvoc/code/app/gui/components/widgets.cpp#L596-L605) 的 `draw_heading` 再把可用宽度扣掉 `fs × 0.57` 后按 `text_clipped` 加省略号；列表标题行结构见 [page_library.ixx:17–22](../../mkvoc/code/app/gui/pages/longcat/voice_library/page_library.ixx#L17-L22)，spacer 在 `bind` 中被设为 stretch。

**机制**：HBox 测量子项时传给标题的可宽为 0（[layout.cppm:175](../imgui_mk/modules/layout.cppm#L175)），所以 `SectionTitle` 的自然 hint 恒为 240 px。分配阶段 `libHeadGrow` 的 stretch 权重先吸收全部余量（[layout.cppm:224–247](../imgui_mk/modules/layout.cppm#L224-L247)），标题在宽卡片上也不会获得超过 240 px。24px 字号下标题实际可排字宽度约 `240 − 24 × 0.57 ≈ 226px`；合并后的 `"音色库 · 1 个音色 · 可用 1"` 仅 8 个汉字在 `1.04 × 24px` 下就约 200px，再加数字、间隔号与空格约 300px，预期会被截断，`singleTitle` 想保住的计数信息显示不全。800×720 进入上下分栏且列表卡高度落在低端时触发 `singleTitle`，正好是文档记录的验收尺寸；现有自检不检查标题文本是否完整。

**建议修复**：让 `SectionTitle::hint` 按当前 `title`/`subtitle` 的自然文本宽度（含前缀与行距）返回，而不是返回常量 240 px 或传入可用宽；再由 `setShrinkPriority` 控制标题先缩。至少给 `libTitle` 显式设置足够的首选宽度或给标题行改为可正确测量的控件。复核 800×720、1000×760 的合并标题是否显示完整；同时顺带检查输出页等使用 `SectionTitle` 的地方，宽窗副标题不应受固定 240 px 限制。

### VOC-A3　应用自检的断言盲区会掩盖前两项

- [gui_checks.cpp:164–188](../../mkvoc/code/app/gui/testing/gui_checks.cpp#L164-L188) 的 `verify_actions` 只把“目标节点、它的直接父节点、以目标为 sibling 的冲突”算作失败；`/resPlay` 等的父是动作行，`previewBody` 列自身的缺口不在范围；`/libPlay` 看不到其祖父 `detailCol` 的缺口。建议沿祖先链检查 `MinimumExceeded` 与 `Overflow`，或在截图检查点直接断言当前页子树的未处理 issue 为零（显式豁免项另列）。
- 对自绘区只用 `clip.h` 当代理，见 MKUI-F2；`resWave`、`libWave` 是自绘 `ChildRegion`，即使被压到最小也未必产生可见 issue。应在给自绘区域补充上报（或应用自检内的文本/矩形断言）后再宣称“参考台词/长名称完整显示”。
- [gui_checks.cpp:190–209](../../mkvoc/code/app/gui/testing/gui_checks.cpp#L190-L209) 的 `verify_split` 以 39em/40em 硬编码方向断言，与应用配置的 20+18.2+0.8em、21.2+17+0.8em 同源却不独立；没有 R4 要求的临界点前一像素/临界点/后一像素往返，也没有选中项、滚动锚点、编辑文本与仍可见输入框焦点的保持断言。新增的 1600×720、800×1040、长名称夹具、模拟播放状态与 434 帧记录确实扩大了覆盖，但仍属固定检查点，不是边界与状态保持证明。
- R5 的自检只观察主窗；标注窗仅在 `open()` 时复制父策略（[annotation_window.cpp:424–444](../../mkvoc/code/app/gui/windows/annotation_window.cpp#L424-L444)），自检未覆盖用户缩放非 100% 时打开标注窗的字号继承，也没有覆盖主窗之后改变缩放时已打开标注窗的预期行为。真实混合 DPI 双屏仍如需求文档所述待验收。
- 文档[工作台设计与验证](../../mkvoc/docs/工作台设计与验证.md)的记录中“800×720 音色库合并标题和计数”“长名称在标记前省略”等自绘文本结论来自截图复核；建议把它们转为自动断言或在文中标明为人工复核，避免与自动化通过混淆。

### VOC-A4　低风险写法：覆盖写入顺序与重复魔法数

- [pages_library.cpp:349–351](../../mkvoc/code/app/gui/pages/longcat/voice_library/pages_library.cpp#L349-L351) 与 [pages_results.cpp:512–516](../../mkvoc/code/app/gui/pages/outputs/pages_results.cpp#L512-L516) 先 `apply_secondary_style` 再整体 `setSizeOverrides(..., {.requireFullText = true})`。目前按钮主题样式没有 `padding`，[components_api.ixx:197–211](../../mkvoc/code/app/gui/components/components_api.ixx#L197-L211) 不会写入尺寸，所以无实际回归；将来主题样式统一加 padding 时该顺序会清掉 `fixedW/fixedH`。建议用 `auto size = mk::sizeOf(button); size.requireFullText = true; setSizeOverrides(...)` 或库提供原位设置。
- 39em、26.5em、23em、19em、15em、12.5em、27.2em、4.85em 等参数分散在页面与测试中，测试重复实现常量会一起漂移。建议至少提取为有注释的命名常量；更根本的是按 MKUI-F3 用分配宽度下的实测内容高度替代可推导的阈值，保留少数视觉设计参数。
- 声音克隆页 [pages_studio.cpp:824–831](../../mkvoc/code/app/gui/pages/longcat/clone/pages_studio.cpp#L824-L831) 的 `voiceCard.fixedH = voice_body_em*fs + 1.9*fs + voiceCol.spacing + 2*voiceCard.paddingY` 当前与头部、间距、内边距一致，修复了 800×720 的参考台词高度；它仍是应用侧手工加总。`voiceBody` 是自绘区域，同样建议上报实际绘制边界，避免后续改字体或间距时再次只靠截图发现裁切。

## 5. 给 MKUI 的验收补充建议

| 建议用例 | 所属 | 目的 |
|---|---|---|
| 纵排自然高度不足：固定行 + 多个默认 `Preferred` 信息行 + 按钮行，在自然高度与最小高度之间取中间值 | MKUI 库内 | 固化 MKUI-F1 的契约；若新增“自然尺寸被压缩”诊断，验证它不误报空间充足项，并区分于 `MinimumExceeded`/`Overflow`。 |
| `responsiveSplit` + 密度切换的两遍测量示例：先定方向，按候选密度改显隐/最小高度，在分配宽度测高再选密度 | MKUI 文档/示例 | 验证 MKUI-F3 的配方，覆盖候选密度切换后重新测量、返回值不沿用旧测量。 |
| 自绘节点多子项或 Canvas 文本上报：一个 `ChildRegion` 内故意让一个文本/块压到另一个可交互项上，或超过祖先裁剪 | MKUI 库内 | 若采纳 MKUI-F2，验证结构化记录能定位到具体子项；若暂不扩展，至少记录当前单矩形模型的能力边界。 |
| 标注窗继承策略与父窗后续变更的时序 | mkvoc 应用 | 明确并验证“打开时继承一次”是预期；若需要实时跟随，补父子传播或由应用订阅设置变更。 |
| 宽屏中间高度扫描 + 合并标题全文校验 | mkvoc 应用 | 覆盖 VOC-A1/A2，不再只测 1600×960、1600×720 端点与容器裁剪框。 |

## 6. 结论

MKUI 这次交付的响应式分栏、收缩优先级、帧诊断和独立缩放/最小客户区接口已经在 mkvoc 里被实质使用，替代了原先容易侵入窗口过程或依赖固定按钮宽度的应用补丁；既有验收记录和接口方向值得肯定。对库方最有价值的接入反馈不是“接口不能用”，而是两处接入后才会暴露的语义与可观测性缺口：默认可收缩到零时静默压缩难以从 `issues` 看出（MKUI-F1），自绘内容仍缺结构化诊断证据（MKUI-F2），以及按分配尺寸选密度缺少两遍测量的明确配方（MKUI-F3）。mkvoc 将把 VOC-A1/A2 视为自身待修复项，并补强 VOC-A3 的断言；若库方补充相关文档、诊断或示例，则后续接入页可以少写魔法数、少依赖人工看截图。

---

本报告只读形成：没有修改 mkvoc 业务源码，没有运行编译、测试或界面复现。估算项以当前主题默认字体度量与布局公式为依据，实际运行时若字体度量、主题或控件样式有变化，数值应以帧记录中的 `allocated/submitted/measured` 为准。
