# MKUI 历史设计与迁移资料

本文收录 2026-12-13 整理的历史方案和迁移记录。维护现有程序时，可通过索引查找原有概念对应的处理方式。新代码请使用[当前设计与接口](../mkui-design.md)和[分模块示例](../../examples/modular_counter/)。

| 分类 | 阅读方法 |
|---|---|
| [**【旧设计·保留】**](#retained) | 原有设计中继续采用的行为和约束。右栏直达新设计的具体规定 |
| [**【旧设计·调整】**](#changed) | 目标保留，但职责、作用域或时序已改变。按新规则理解原需求 |
| [**【废弃机制】**](#retired) | 不进入目标设计的接口、实现路径及替代方式。只用于识别历史代码 |
| [**【工程记录】**](#records) | 类型映射、布局验收编号、历史开发环境和迁移结果 |
| [**【历史原文】**](#archive) | 合并前的 10 份资料，按主题折叠。保留原文的时间背景，不新增兼容要求 |

<a id="retained"></a>

## 1. 【旧设计·保留】

### 1.1 引擎、静态 UI 与页面

| 原始依据 | 继续采用的部分 | 新设计 |
|---|---|---|
| [引擎 §1–2](#source-engine) | 进程内一个引擎，UI 线程创建并发布实例。允许同类型多开。窗口标题、平台 ID 和应用实例 ID 各自独立 | [引擎边界](../mkui-design.md#scope) |
| [所有权 §1–3](#source-ownership) | 由引擎独占窗口实例，弱句柄不延长寿命，注册槽使用代次防止旧消息进入同名新实例 | [统一 UI 树](../mkui-design.md#tree) |
| [Builder §1–3](#source-builder) | 布局描述和真实控件分开，`decltype` 只推导类型，框架在挂载时一次性设置初值。静态子项按成员和元组持有 | [Builder](../mkui-design.md#builder) |
| [Builder §4](#source-builder) | 模型只接触业务数据。视图负责控件路径、格式化与绑定，入口协调实例。测量和绘制不触发业务命令 | [开发约定](../mkui-design.md#engineering) |
| [计数器](#source-counter) | 增减、重置、整数边界处理、单个处理函数替换和双实例隔离 | [计数器完整示例](../mkui-design.md#counter) |
| [引擎 §3.2](#source-engine) | 模板参数 `R` 传对象类型，`const R` 用于只读。`R = void` 省略资源指针。换绑显式更新各借用方 | [资源所有权](../mkui-design.md#lifetime) |
| [控件层](#source-controls)与[引擎 §3.4](#source-engine) | 页面目录、嵌套分组、页面外框和当前页绘制。框架在挂载时自动装配，隐藏保留状态，卸载清除回调 | [页面自动装配](../mkui-design.md#builder) |

### 1.2 布局、投递与渲染

| 原始依据 | 继续采用的部分 | 新设计 |
|---|---|---|
| [布局 §2–4](#source-layout) | 多布局同窗、四边留白、行列分配、锚点、叠放、控件尺寸与实际命中区域一致 | [布局与输入](../mkui-design.md#layout) |
| [布局 §6–7](#source-layout) | 显式位置、身份与顺序稳定。回调中移除尚未绘制的节点立即失效，当前对象等回调退出再释放 | [挂载与解绑](../mkui-design.md#lifetime) |
| [控件层](#source-controls) | 分割比例、页签组、拖动分隔条、固定和可变行高列表、按可见区域提交 | [停靠](../mkui-design.md#docking) · [虚拟化](../mkui-design.md#dirty) |
| [投递 §3–5](#source-post) | 先入队后唤醒，同窗 FIFO，锁外执行，有限批次，隐藏继续收消息。成功入队与业务成功分开确认 | [跨线程通信](../mkui-design.md#messages) |
| [引擎 §4](#source-engine) | 有截止时间的按需调度。可靠命令、最新进度和未消费帧采用不同策略。限帧不拖延消息 | [调度](../mkui-design.md#scheduler) |
| [引擎 §5](#source-engine) | 输入只交付一次。焦点、鼠标捕获、中文输入、剪贴板和文件回调归属明确。窗口坐标和像素尺寸分开计算 | [输入与 DPI](../mkui-design.md#layout) |
| [引擎 §6](#source-engine) | 深复制帧、纹理版本、GPU 在途资源、呈现同步、表面与交换链重建、关闭回执 | [异步渲染](../mkui-design.md#render) |
| [模块重构](#source-modules)、[迁移手册](#source-cookbook)与[报告](#source-report) | C++23 模块，`import mkui;`，`Mk::mkui`，公开模块与第三方原生类型隔离，独立消费工程验证 | [工程与 SDK](../mkui-design.md#engineering) |
| [引擎 §8](#source-engine) | 固定环境、预热、重复采样、区分输入与呈现时间，记录分位数、内存和资源积压 | [验收与性能度量](../mkui-design.md#acceptance) |

<a id="changed"></a>

## 2. 【旧设计·调整】

| 沿用的目标 | 旧规则的局限 | 当前约定 |
|---|---|---|
| 一个窗口可有多个子窗口 | 父子关系只决定关闭和独立窗口的从属关系 | 创建时声明内嵌或浮动，逻辑父子关系在承载切换后保持 |
| 每个窗口独立更新 | 独立更新曾等同独立原生窗口、上下文和交换链 | 逻辑窗口独立接收事件与状态。内嵌窗口合并到宿主呈现，浮动窗口拥有独立目标 |
| 统一树遍历 | 只处理指定根控件会漏掉额外挂载的布局 | 通过统一挂载入口登记所有直接内容。结构查看、布局、挂载和销毁各有明确的遍历边界 |
| 页面就绪与清理 | 依赖业务类声明同名钩子完成常规装配 | 框架负责默认工作，业务显式绑定动作，资源按所有权析构 |
| 视图更新 | 修改普通字段时框架不能自动确认失效范围 | 受控属性触发局部失效，业务模型通过消息或赋值交付变化 |
| 运行中替换区域 | 单个中央项承担特殊的原位替换语义 | 对任意直接位置使用挂载句柄。位置不变，旧控件身份撤销 |
| 跨窗口访问 | 发送端公开接收窗口类型可能导致 C++ 模块相互引用 | 接收者实现 `onMessage(M)`，入口生成 `Sender<M>`。业务依赖消息类型即可 |
| 窗口状态持久化 | 标题、页签顺序号和运行时地址无法跨次启动稳定识别 | 按业务键和格式版本保存。校验父关系、显示器、边界与分割比例后一次提交 |

<a id="retired"></a>

## 3. 【废弃机制】

**判定规则**　以下内容只出现在旧 SDK、旧需求或讨论过程的记录中。目标架构不提供新旧并存、自动探测旧签名、失败后切回旧后端等路径。

| 废弃机制 | 原因 | 唯一替代方式 |
|---|---|---|
| `MainWindow` 包装类、静态业务窗口自动注册、各自启动循环 | 构造顺序、发布和调度所有权分散 | `Mk::engine()`、`en.create<T>()`、`en.run()` |
| 以父 ID 重载顶层创建、事后隐式换父 | 无法从调用处读出父子关系和承载类型 | `parent.createChild<T>(title, placement)` |
| `UiContext`、`setup(ctx)`、按签名扫描并调用 `init`、`ready`、`cleanup` | 可能重复初始化或遗漏业务动作 | `explicit T(Mk::window&)`，业务显式构造，框架管理挂载和解绑 |
| 引擎隐式调用 `layout().apply(root)`、要求窗口有唯一 `screen.root` | 限制多布局并让初始化时序隐蔽 | 业务显式应用布局。普通控件和布局根均可直接用 `window.mountWidget(...)` 挂载 |
| 草案中的 `window.add(...)` | 名称未说明操作对象、挂载关系和所有权 | [`window.mountWidget(widget)`](../mkui-design.md#mount-widget) 借用已有控件，返回挂载句柄。子窗口使用 `createChild<T>` 创建 |
| 旧 `addWidget` 和 `setCentralWidget` 双入口、对称边距兼容重载 | 挂载、位置与尺寸操作彼此耦合 | `mountWidget`、`replace`、`remove`、`setPlacement`、`setPadding` |
| 另存一套平行窗口树、控件逐个注册到全局哈希表 | 多处更新相同边，静态控件付出多余开销 | 统一逻辑树。注册表只管实例身份与所有权，静态访问按路径展开 |
| 父子窗口双向强持有、后台直接修改控件、把可变裸指针传给渲染线程 | 循环持有、悬空访问与并发写入风险 | 非拥有句柄、值消息和不可变帧快照 |
| `WindowEndpoint<Screen, Message>` 作为业务侧发送类型 | 业务被迫依赖目标类 | `Sender<Message>`，派发函数由入口实例化 |
| 逐项绘制前线性查询整个登记表、全局版本清空所有尺寸缓存 | 可能造成重复扫描和无关窗口重新测量 | 槽位与代次、局部版本、测量缓存和脏标记 |
| 公开头文件树及原生图形类型进入 SDK | 暴露第三方实现和编译配置 | 命名模块、MKUI 值类型与实现单元 |
| 多后端选择、同步绘制原型、运行时同步开关和回退策略 | 增加第二套渲染与资源寿命规则 | SDL3 + Vulkan 异步渲染，能力不足时明确报告 |

<a id="records"></a>

## 4. 工程记录与索引

<a id="modules"></a>

### 4.1 命名模块与类型映射

[重构方案](#source-modules)记录第三方实现隔离、CMake 文件集和交付边界。[实施报告](#source-report)保留 2026-12-11 当时的编译、测试与独立消费记录。报告中的版本、目标数量和测试结果只描述当时的工程。

| 原有接口依赖 | 模块化后的表达 |
|---|---|
| 原生坐标、矩形和颜色 | MKUI 的 `Vec2`、`Rect`、`Color32` 等值类型 |
| 字体、纹理和底层绘制资源 | 框架资源句柄与 `Canvas`，实际解析留在后端 |
| 原生状态、标志和绘制函数 | 控件层使用框架枚举、作用域对象和 `backend` 接口 |
| 包含 UI 实现头、手工查找第三方头 | 应用导入 `std`、`mkui` 并链接 `Mk::mkui` |

完整类型、标志、函数映射和示例见[模块迁移手册](#source-cookbook)第 3 至 6 节。

<a id="layout-cases"></a>

### 4.2 布局验收编号

| [原窗口布局验收项](#source-layout) | 行为 | [新设计验收矩阵](../mkui-design.md#acceptance) |
|---|---|---|
| A01、A03、A11 | 单项内容区、多项登记、中央项替换 | UI-03 |
| A02、A05 | 纵排尺寸、隐藏项释放空间、布局切换后状态保持 | LY-01、UI-03 |
| A04、A06、A07 | 固定尺寸、边缘锚点、叠放与穿透命中 | LY-02、LY-03 |
| A08、A09 | 帧内增删、极小区域裁剪和恢复 | UI-04、LY-04 |
| A10 | 独立 SDK 消费、字体与跨屏布局 | SDK-01、IN-01、GPU-01 |

<a id="windows-sdk"></a>

### 4.3 Windows 开发环境记录

原引擎方案附录记录了 Windows x64、MSVC、Release 静态运行库、SDL3 3.4.22 和 Vulkan SDK 1.4.363.1。上述版本用于复现实验，具体项目以目标配置为准。详细构建参数见[引擎记录](#source-engine)附录 A。

<a id="archive"></a>

## 5. 历史原文

按主题合并以下 10 份原始资料。可展开各项查看原始代码、图表、迁移依据和历史验收记录。已移除重复的导航提示，统一相对链接和标题层级。历史正文中的“当前”“已实现”“待验证”等表述均相对于原文编写时间。涉及旧接口、旧命令或备选实现时，按本文第 1 至 3 节判断取舍。

- [引擎与平台](#source-engine)　SDL3、Vulkan、异步交付和 Windows 环境
- [窗口与统一 UI 树](#source-ownership)　所有权、窗口创建和跨模块通信讨论稿
- [链式 Builder](#source-builder)　类型推导、业务职责和原始示例应用页面
- [计数器](#source-counter)　工厂模板展开和早期单文件示例
- [窗口布局](#source-layout)　原始 A01–A11 验收项和实施记录
- [跨线程投递](#source-post)　队列、唤醒和任务生命周期
- [控件层](#source-controls)　原始控件清单、组件约束和页面装配
- [模块化设计](#source-modules)　公开边界、模块拆分与构建批次
- [模块化手册](#source-cookbook)　类型和调用映射、迁移规则及示例
- [模块化实施报告](#source-report)　历史交付与验收记录

<a id="source-engine"></a>

### 5.1 引擎与平台

<details><summary>展开历史记录 · SDL3、Vulkan、异步交付和 Windows 环境</summary>

> **历史资料**　原文件 `docs/wg2/sdl3-vulkan-engine-design.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

**实现状态**　Windows x64 已接入 [Dear ImGui 1.93.1](../../imgui/include/imgui.h)、SDL3 和 Vulkan。构建时选择 `MKUI_BACKEND=GLFW_OPENGL3`（默认）或 `SDL3_VULKAN`。[构建说明](../../README.md#多窗口和链式布局)和[可执行工作台](../../examples/workspace/main.cpp)给出了两种组合共用的入口。下文保留设计依据、迁移顺序与分平台验收计划。

**已导出的接口**　[mkui:engine](../../imgui_mk/modules/engine.cppm) 提供 `Mk::engine()`。在 UI 线程调用 `create<Screen>(name, parent = {}, width = 960, height = 640)`，窗口由引擎持有。失效的父窗口会触发 `std::invalid_argument`，底层初始化失败会触发 `std::runtime_error`。句柄的 `get()`、`getWindow()` 和 `engine.find<T>(id)` 返回借用指针，关闭后重新查询会得到空指针。后台只持有 `handle.endpoint<Message>()`，通过 `post(message)` 派发给屏幕的 `onMessage(Message)`。

- 屏幕拥有 `root`。可选的 `layout().apply(root)` 在挂载时执行一次。引擎从父到子执行 `init()` 或 `init(ctx)`，同时具备两者时只调用前者，随后按子到父顺序调用 `ready()` 或 `ready(ctx)`。遍历支持 `children` 元组、原生 `child`、复合组件的 `root` 及自定义 `visitChildren(visitor)`，清理时子节点先行并解除资源借用。
- 窗口可实现 `onShow()`、`onHide()`、`onResize(w, h)`、`onCloseRequest()` 和 `cleanup()`。关闭请求可以返回 `Mk::CloseAction::Close`、`Hide` 或 `Reject`，也接受布尔值。父窗真正关闭时从属窗先释放。工作台将波形窗也挂在主窗下便于一起退出，省略父 ID 即可独立存活。
- 配置 `MKUI_VULKAN_ASYNC_DEFAULT=ON` 的 SDK 默认异步，进程可用 `MKUI_VULKAN_ASYNC=0` 强制同步。异步模式使用一个渲染线程和每窗口一份可替换的待消费快照。纹理修改时保存完整像素版本，未变版本由快照共享。内置重置和采样回调会编码到快照中，其他自定义绘制回调会报错，使用它们的应用请选同步模式。可用 `window::presentMode()` 查询呈现模式，用 `MKUI_FRAME_STATS=1` 记录帧阶段。
- 支持交换链维护扩展时按呈现栅栏回收。缺少扩展时跟踪后继交换链的再次取图，在积压或退出时保守等待设备空闲，这条路径无法给出相同的呈现完成保证。P4 以性能数据为前提，P6 仍需各平台独立交付。

**建议决策**　保留 C++23 模块、静态控件树、布局算法和事件驱动模式。引擎在主线程管理 SDL3 窗口、输入、控件生命周期和 Dear ImGui。每个窗口独立决定何时生成一帧，使用自己的 Vulkan 表面和交换链。先用一个渲染线程处理所有就绪窗口。确认命令录制占用显著后，再让不同窗口的录制任务并行。

**先验证最容易推翻方案的假设。** 在 Windows 上同时打开一个带中文输入框的主窗口和一个持续显示波形的工具窗口。分别观察输入是否串窗，以及波形窗口缩放、最小化或等待呈现时，主窗口是否仍能处理输入。只完成单窗口三角形或 ImGui Demo 无法回答这两个问题。

| 从哪里开始看 | 对应问题 |
|---|---|
| [1. 应用的写法](#app) | 示例应用的 A、B、C 三个模块怎样创建、通信和关闭 |
| [2. 引擎与线程](#engine) | 单一引擎如何管理多窗口，UI 和 GPU 之间交付什么 |
| [3. 控件与生命周期](#lifetime) | 谁构建 UI 树，[原生控件怎样声明和绑定资源](#widget-resources)，Qt 机制如何对应 |
| [4. 消息和调度](#scheduling) | 训练结果怎样到达正确窗口，慢窗口如何避免拖住其他窗口 |
| [5. SDL3 接入](#platform) | 事件路由、中文输入、跨屏缩放和系统服务 |
| [6. Vulkan 接入](#vulkan) | 多交换链、命令录制、同步、字体和交换链重建 |
| [7. 迁移路线](#migration) | 对应仓库文件、构建依赖、实施顺序和回退方式 |
| [7.2 依赖与 ImGui 源码升级](#dependencies) | 使用哪个版本、哪些文件必须同步、如何接入本机 SDL3 和 Vulkan |
| [8. 验收计划](#acceptance) | 怎样判断正确、流畅以及值不值得继续并行化 |
| [附录 A. Windows 开发环境](#source-windows-sdk) | 本机 SDL3 路径、Vulkan SDK 组件与配置参数 |

<a id="app"></a>

#### 1. 应用的写法

##### 1.1 用示例工作台定义目标

| 模块 | 自己持有 | 对外能力 | 建议刷新策略 |
|---|---|---|---|
| A 主窗口 | 标题、侧栏、状态栏、工程会话 | 接收状态、打开 B 或 C | 输入或状态改变时刷新 |
| B 训练窗口 | 参数、进度、日志及训练会话引用 | 请求训练、展示结果 | 进度合并，演示上限 10 Hz |
| C 音频窗口 | 播放状态、波形显示数据 | 接收预览请求 | 播放时尝试 60 或 120 Hz，暂停后按需刷新 |

刷新数字是原型负载，实际显示取决于设备、刷新率、呈现模式和调度。音频采集、训练和推理由独立服务管理，不跟随 UI 帧率执行。SDL 音频和训练引擎的迁移不属于本次窗口重构。

##### 1.2 推荐的应用入口

下列代码省略错误分支。`MainScreen`、`TrainingScreen` 与 `AudioScreen` 是应用模块。统一通过 `Mk::engine().create<T>()` 建窗。

~~~cpp
int main() {
    auto& engine = Mk::engine();

    auto shell = engine.create<MainScreen>("main");
    auto training = engine.create<TrainingScreen>("training", shell.id());
    auto audio = engine.create<AudioScreen>("audio");

    bindWorkspace(shell, training, audio);
    return engine.run();
}
~~~

- `create<T>` 在 UI 线程创建窗口实例和稳定地址的界面对象，完成控件树装配，返回类型化的弱句柄。生产接口要能报告建窗、设备或表面初始化失败，半成品不公开给其他模块。
- `shell.id()` 是父窗口实例的句柄。主窗口退出时关闭从属的 B。独立的 C 默认继续运行，全部窗口真正销毁后引擎退出。若产品要求关闭主窗即退出，由应用发出显式退出请求。
- 同一类型可以多开，例如 `training-1` 和 `training-2`。主线程使用检查过有效性的 `find<TrainingScreen>(id)`。跨线程只发消息。逻辑名称供配置和诊断使用，异步投递在取得端点时就绑定实例。
- `create` 到 `run` 之间统一完成控制器连接。依赖其他窗口的功能通过参数或控制器注入，单个窗口的 `ready` 不假定未来才创建的其他窗口已经存在。

##### 1.3 A、B、C 互相通信

~~~text
应用入口 / 工作台控制器
  ├── 持有 A、B、C 的弱句柄
  ├── 接收 B 完成训练的结果
  ├── 通知 A 更新状态
  └── 用户要求预览时通知 C

A、B、C 分别依赖 MKUI 和业务消息定义
MKUI 核心不导入任何应用模块
~~~

~~~cpp
// 业务消息模块只依赖标准库。接收端实现相应的 onMessage 重载。
struct SetStatus { std::string text; };
struct PreviewAudio { std::filesystem::path path; };

auto mainTarget = shell.endpoint<SetStatus>();
auto audioTarget = audio.endpoint<PreviewAudio>();

// 端点按值交给业务服务。发送者检查返回值，接收侧决定如何展示。
bool statusQueued = mainTarget.post(SetStatus{"训练完成"});
bool previewQueued = audioTarget.post(PreviewAudio{resultPath});
~~~

B 不需要了解 A 的 `Label` 路径或 C 的具体类。若接收者已关闭，业务服务保留任务结果，UI 通知可丢弃。需要可靠确认时另设任务 ID 和业务回执。`post` 成功仅表示入队。一次训练可以完成而不自动打开预览，策略由控制器决定。

**现在就能利用的能力**　[UiPoster](../../imgui_mk/modules/window.cppm#L53) 已可在 UI 线程通过 `window.poster()` 获取。`poster.post(fn)` 可承载上面的类型化消息。目标端点内部将值移入任务，派发时重新校验接收者。当前 [EventBus](../../imgui_mk/modules/events.cppm) 是同步调用，用于 UI 线程内广播。工作线程不可借 `emit` 直接执行 UI 回调。

<a id="engine"></a>

#### 2. 引擎与线程

##### 2.1 先分清三种独立性

| 能力 | 方案承诺 | 边界 |
|---|---|---|
| 窗口独立刷新 | 每个窗口独立标记脏状态、帧上限、尺寸、交换链和帧资源 | 不要求其他窗口同时有一帧可画 |
| GPU 命令独立生成 | 由窗口快照产生独立命令，按需分配给工作线程 | 共享设备和队列仍会发生竞争，驱动的呈现调用可能阻塞 |
| 每窗口单独处理系统事件和 UI 逻辑 | 本方案集中到 SDL 视频主线程 | 一个慢 UI 回调仍会影响所有窗口，耗时业务必须离开 UI 线程 |

SDL3 的 [创建窗口](https://wiki.libsdl.org/SDL3/SDL_CreateWindow)、[销毁窗口](https://wiki.libsdl.org/SDL3/SDL_DestroyWindow) 和 [事件轮询](https://wiki.libsdl.org/SDL3/SDL_PollEvent) 均有主线程限制。仓库 [Dear ImGui 的当前上下文指针](../../imgui/src/imgui.cpp#L1475) 也由多次 ImGui 调用共享。单换 Vulkan 无法允许各线程同时访问控件。

##### 2.2 目标运行图

~~~text
训练、解码、文件任务 ── 值消息 / 只读业务快照 ──────┐
                                                   ▼
SDL3 输入 ── 窗口 ID 路由 ──► Engine 主线程 ◄── 每窗口 UiQueue
                                │
                       生命周期、事件、布局、ImGui
                                │
                 ┌──────────────┴───────────────────┐
                 ▼                                  ▼
        A 最新可替换的绘制快照             B、C 各自的绘制快照
                 └──────────────┬───────────────────┘
                                ▼
              渲染线程按窗口轮转，取图、录制、提交、呈现
                       │                    ▲
                       └─ 可选并行录制任务 ─┘
                                │
                       提交结果、资源回收通知
                                ▼
                       Engine 主线程处理回执
~~~

**所有权和线程规则**

| 对象 | 唯一写入方 | 其他线程可以持有什么 |
|---|---|---|
| 窗口注册表、SDL 窗口、事件路由、控件树、ImGui 上下文 | 主线程 | 实例 ID、弱投递端点 |
| 原生控件的 `resource` 指针和窗口内的显示状态 | UI 主线程 | 按值传递的消息，不能持有控件或其资源指针 |
| 训练模型的计算状态 | 所属业务服务 | 结果副本或只读快照 |
| 已发布的绘制快照 | 发布后只读 | 持有快照和纹理版本的引用 |
| Vulkan 设备级管理、交换链、队列操作、GPU 资源退休 | 渲染负责人，原型同步阶段由主线程承担 | 每个执行者只写自己正在录制的命令缓冲 |
| SDL 窗口和 Vulkan 表面的创建、释放 | 主线程与渲染负责人握手，在 SDL 主线程完成平台相关操作 | 销毁前必须拿到该窗口的渲染释放回执 |

主线程不得持有窗口注册表锁等待 GPU 或执行用户代码。渲染线程不访问 `root`、裸业务指针或 `ImGui::GetIO()`。窗口正在等待显卡回执时，主线程仍处理 SDL 事件、其他窗口和取消消息。

##### 2.3 窗口创建与调度

[引擎注册表](../../imgui_mk/src/window_registry.cpp)管理类型化窗口实例和代次，由引擎独占的 [WindowLoop](../../imgui_mk/modules/window.cppm) 统一调度。离线测试可注入假时钟与假窗口。

- `create<T>` 完成挂载后才把窗口加入调度。复制 `WindowHandle` 不改变所有权和调度次数。
- 使用 `WindowId{slot, generation}`。关闭时立即撤销对外访问，旧句柄在槽位复用后仍失效。SDL 窗口 ID 只用于分发输入。
- 窗口实例持有自己的状态与事件通道。需要共享时，应用显式连接窗口或模型。
- 静态控件用 `at<>` 本地查找。引擎只给需要跨帧定位的动态对象建立弱句柄，避免为每个标签建立全局哈希表。

<a id="lifetime"></a>

#### 3. 引擎建树、原生控件资源模板和生命周期

##### 3.1 谁拥有控件

引擎有两种入口，所有权在创建时确定。

| 入口 | 拥有者 | 关闭时 |
|---|---|---|
| 新 `engine.create<Screen>()` | 引擎持有地址稳定的窗口实例，实例持有资源和 `Root` | 引擎清理后释放实例 |

引擎建树指它调用类型化工厂，原地构造一次根对象，应用 Builder 配置，登记父子关系和所属窗口。实际叶子依然由 `std::tuple<Children...>` 或 `Card::child` 持有。不能再由注册表逐个 `delete`。窗口间的从属关系单独登记，子窗口不占父窗口布局的一行。

[链式 Builder 设计](#source-builder) 与 [完整计数器代码](#source-counter) 可继续使用。布局可以声明控件需要的资源类型，实际对象地址和业务回调留给装配阶段。挂载前后不移动已经绑定自身回调的对象。

<a id="widget-resources"></a>

##### 3.2 给框架原生控件增加资源模板参数

**框架提供可选的资源类型参数 `R`，应用定义资源结构体并传入对象地址。** 例如 `mk::ProgressBar<"progress", const TrainingState>` 直接在进度条实例上提供 `const TrainingState* resource = nullptr`。同一个原生控件就能完成布局、绘制和资源访问，无需派生控件或额外的包装节点。[工作台](../../examples/workspace/main.cpp)使用了下面的资源接口。

| 控件声明 | 实例上的资源 | 适用情况 |
|---|---|---|
| `mk::Label<"title">` | 默认 `R = void`，不生成资源指针成员 | 只有静态文案 |
| `mk::Label<"status", const TrainingState>` | `const TrainingState* resource` | 只读显示训练状态 |
| `mk::InputText<"name", 128, EditState>` | `EditState* resource` | 操作此输入框的编辑状态 |
| `mk::Button<"cancel", std::function<void()>, TrainingActions>` | `TrainingActions* resource` | 绑定控制器提供的操作 |

传给 `R` 的是对象类型，可以带 `const`。传入指针或引用类型时给出编译期诊断，避免生成二级指针。无资源版本保持原有字段和构造方式，不存放占位的 `void*`。有资源版本只借用一个指针，不构造、复制或释放业务对象。私有和共享由绑定的对象地址决定，多个控件可以指向同一个实例。

###### 3.2.1 直接使用原生标签、进度条和按钮

下面的训练窗口复用现有 [Label::textFn](../../imgui_mk/modules/controls_atoms.cppm#L15)、[ProgressBar::fractionFn](../../imgui_mk/modules/controls_display.cppm#L31) 和 [Button::setOnClick](../../imgui_mk/modules/controls_atoms.cppm#L64)。框架只提供类型化指针，应用决定读取哪个字段、触发哪个动作。

~~~cpp
namespace mk = Mk::wg2;

struct TrainingState {
    std::string status = "等待训练";
    float fraction = 0.0f;
};

struct TrainingActions {
    std::function<void()> cancel;
};

struct TrainingScreen {
    using Root = mk::BasicVBox<"training", TrainingState,
        mk::Label<"title">,
        mk::Label<"status", const TrainingState>,
        mk::ProgressBar<"progress", const TrainingState>,
        mk::Button<"cancel", std::function<void()>, TrainingActions>>;

    TrainingState state{};
    TrainingActions actions{};
    Root root{};

    void init() {
        root.resource = &state;
        root.at<"title">().text = "训练任务";
        auto& status = root.at<"status">();
        auto& progress = root.at<"progress">();
        auto& cancel = root.at<"cancel">();

        status.resource = root.resource;
        progress.resource = root.resource;
        cancel.resource = &actions;
        cancel.label = "取消训练";

        status.textFn = [w = &status] {
            return w->resource ? w->resource->status : std::string{};
        };
        progress.fractionFn = [w = &progress] {
            return w->resource ? w->resource->fraction : 0.0f;
        };
        cancel.setOnClick([w = &cancel] {
            if (auto* a = w->resource; a && a->cancel) a->cancel();
        });
    }
};
~~~

控制器在 `bindWorkspace` 中连接各实例的 `actions.cancel`。训练服务按窗口端点投递进度，UI 线程更新对应的 `state` 并请求下一帧。两个训练窗口使用完全相同的 `Root` 类型，各自绑定自己的 `state` 和 `actions`。标签和进度条共享本窗口的状态，按钮只能访问取消操作。

###### 3.2.2 模板参数位置与兼容性

| 现有原生控件 | 声明规则 | 兼容要求 |
|---|---|---|
| [基础控件](../../imgui_mk/modules/controls_atoms.cppm)、[显示控件](../../imgui_mk/modules/controls_display.cppm)、[输入控件](../../imgui_mk/modules/controls_input.cppm) | 固定参数末尾追加 `class R = void`，如 `Label<Id, R>`、`Button<Id, Click, R>`、`InputText<Id, N, R>` | 保留 `Click`、容量和数值类型的位置与默认值。工厂及 `InputInt` 等别名同步转发资源类型 |
| [Card](../../imgui_mk/modules/controls_container.cppm#L717)、单子项装饰控件、[RuntimeList](../../imgui_mk/modules/layout.cppm#L966) 等 | 采用 `Card<Id, Child, R>`、`RuntimeList<Id, R>` 等形式 | 容器与子项独立选择资源类型，容器资源不占子项位置 |
| [VBox、HBox、Grid、Wrap、Overlay](../../imgui_mk/modules/layout.cppm#L328)、[TabBar](../../imgui_mk/modules/controls_container.cppm#L257)、[Tree](../../imgui_mk/modules/controls_composite.cppm#L106) 等 | 原生实现采用 `BasicVBox<Id, R, Children...>` 等形式，资源参数放在类型包之前 | 旧名 `VBox<Id, Children...>` 是 `BasicVBox<Id, void, Children...>` 的别名。保留 `children`、`at<>()`、ID 和布局顺序 |
| [ToastHost](../../imgui_mk/modules/controls_container.cppm#L1123) 等原本无模板参数的控件 | 原生实现采用 `BasicToastHost<R>`，保留 `ToastHost` 为 `BasicToastHost<void>` 的别名 | 现有 `widget<mk::ToastHost>()` 继续可用 |

采用 `BasicVBox` 是为了让 `Children...` 继续位于模板参数末尾。它本身就是存放 `children` 的原生容器，整棵树只有一个纵向布局节点。旧名和新名共用一次实现。`Mk::window` 由引擎创建，应用通过 `ctx.window` 或 `handle.getWindow()` 在 UI 线程借用，窗口级资源由界面实例持有。

###### 3.2.3 绑定、换绑与释放

1. **显式绑定。** 资源先于 `root` 构造。引擎将树放到稳定地址后，由界面 `init()` 或 `init(ctx)` 为需要资源的控件赋值。首版不从父节点、`UiContext` 或全局注册表自动查找同类型对象。`UiContext` 继续提供窗口和事件总线。
2. **按实例访问。** 回调读取控件当前的 `resource`。未绑定时按上例显示空值或跳过动作。普通的 `text`、`fraction`、`onClick` 仍按原有规则工作，赋值给 `resource` 本身不触发刷新或业务命令。
3. **安全换绑。** 在 UI 线程、当前回调和树遍历结束后，统一更新所有借用方并请求刷新。`progress.resource = root.resource` 只复制当时的地址，后来仅修改根指针不会改变子项。工作线程与渲染快照都不保存这些地址。
4. **解除绑定。** 隐藏时保留指针。真正卸载时停止投递和外部订阅，完成仍需资源的清理钩子，解除回调与借用，再销毁控件和资源。外部持有的资源必须存活到最后一个借用方解除绑定。

##### 3.3 有限的生命周期钩子

| 顺序 | MKUI 约定 | 对应思想 |
|---|---|---|
| 1 | 创建界面和资源，构造 `root` 并应用布局初值 | [Qt Designer 的 setupUi](https://doc.qt.io/qt-6/designer-using-a-ui-file.html) |
| 2 | `attach` 关联窗口和父节点，确保控件地址稳定 | [Qt 对象树](https://doc.qt.io/qt-6/objecttrees.html) |
| 3 | 先由宿主显式绑定原生控件资源，再从父到子初始化子树。每个对象只调用 `init()` 或 `init(ctx)` 之一 | 初始化依赖和订阅 |
| 4 | 新入口从子到父 `ready()`，一个窗口内完成后再接入跨窗口控制器 | 借鉴 [QML 组件完成](https://doc.qt.io/qt-6/qqmlparserstatus.html) |
| 5 | `onShow`、`onHide`、`onResize` 按实际状态变化发送 | [QWidget 可见性事件](https://doc.qt.io/qt-6/qwidget.html#showEvent) |
| 6 | `onCloseRequest` 先决定拒绝、只隐藏或真正关闭 | [QCloseEvent](https://doc.qt.io/qt-6/qcloseevent.html) |
| 7 | 退出当前调用栈，先清子节点再清父节点，释放回执完成后销毁 | [QObject::deleteLater](https://doc.qt.io/qt-6/qobject.html#deleteLater) |

Qt 的 API 在这里用作设计参照。MKUI 的遍历次序由本项目明确规定。所有钩子可选。挂载和卸载遵循以下约定。

1. [挂载与卸载](../../imgui_mk/modules/engine.cppm) 由引擎执行。初始化先父后子，全部初始化后再依次执行子节点和父节点的 `ready`。清理先子后父。
2. 对每个组件依次尝试 `visitChildren(visitor)`、`children` 元组、`child` 或 `root`，只取第一个适用的路径。自定义访问函数按一致的顺序给出每个子对象一次。
3. 只隐藏保留订阅、UI 状态及投递能力，恢复时请求一帧。真正关闭先完成拒绝关闭的判断，再进入不可逆的关闭阶段。当前 [beginClose](../../imgui_mk/src/window_impl.cpp#L603) 会停止投递，否决逻辑必须放在它之前。需要保存布局时，在屏幕 `cleanup` 中使用仍有效的窗口。

##### 3.4 默认页面装配和清理

[PageBook](../../imgui_mk/modules/controls_container.cppm) 的第四个模板参数可指定页面目录。普通页提供 `title` 和 `root` 即可。页面需要自绘时可提供 `draw(const Rect&)`。用 `PageGroup` 嵌套分组，用 `FramedPage<Content, Frame>` 复用统一外框。目录是屏幕实例的数据，挂载时自动生成导航和绘制回调。隐藏时保留，真正卸载时清除。没有静态目录的页簿可以按需调用 `addPage`。

应用只在需要额外操作时实现 `ready` 或 `cleanup`。前者可以读取已装配的页簿，后者可以趁原生窗口仍有效时保存布局。引擎解除父节点和控件的 `resource` 借用，清空窗口事件通道，让外部订阅失效。解绑不会释放应用拥有的资源，也不会自动写入磁盘。

<a id="scheduling"></a>

#### 4. 消息、帧率和背压

##### 4.1 每个窗口有独立的截止时间

[主循环](../../imgui_mk/modules/window.cppm)按窗口维护帧期限，从所有待处理窗口中选择最早唤醒时间。投递任务与渲染节拍分开，隐藏或最小化窗口仍能处理任务。Vulkan 后端另外跟踪像素尺寸、交换链、在途帧与重试时间。

~~~text
每轮主线程
  1. 有待处理任务或到期窗口就立即轮询，否则等到最近的截止时间
  2. 处理 SDL 事件，先处理等待函数已取出的第一个事件
  3. 为所有窗口划定本轮任务批次，再轮转派发
  4. 处理渲染回执和允许执行的关闭请求
  5. 对每个可见、非零像素且到期的窗口
       切换 ImGuiContext → 处理输入和主题 → onFrame → 布局和绘制
       需要呈现时发布快照，只需空闲逻辑时沿用原有行为
  6. 应用延迟增删，计算下一轮等待时间
~~~

- 训练通知、关闭和 UI 任务不等下一次限帧。当所有窗口都被最小化时仍处理消息，跳过无意义的绘制。隐藏期间积累的最新状态在恢复后第一帧可见。
- [现有空闲逻辑](../../imgui_mk/src/window_impl.cpp#L676) 会在有帧回调的窗口中维持必要的 ImGui 活跃状态。迁移时保留对子窗口点击、焦点、拖动的行为，不能只调用 `onFrame` 就跳过其余 UI 构建。
- 帧生成中再次请求刷新，保留到下一轮。帧号区分 UI 构建、渲染提交和呈现请求，不把成功进入队列计成屏幕已经显示。
- 延期窗口恢复时只提交当前最新状态，不补绘所有错过的帧。限帧设置是上限，事件驱动窗口空闲时不持续请求 GPU。

##### 4.2 三类数据分开排队

| 数据 | 处理方式 | 队列满或目标关闭 |
|---|---|---|
| 点击命令、任务完成、取消结果 | 每窗口 FIFO，保留 [UiQueue](../../imgui_mk/src/ui_queue.cpp) 的短锁、锁外执行、分批与关闭语义 | 不静默合并，调用方处理明确的投递失败，业务结果由服务持有 |
| 高频进度、波形采样 | 业务侧保存最新快照，首次变脏时投递通知 | 消费后检查版本防漏通知，日志和最终结果走独立通道 |
| 可替换的绘制帧 | 每窗口至多一份未取走的最新帧，已交 GPU 的帧另计 | 只替换尚未消费的绘制快照。纹理更新、销毁通知和回执不能随帧丢弃 |

SDL 只负责唤醒。生产者把任务放进 MKUI 队列，空转非空时推送已注册的用户事件。事件不携带裸窗口指针或业务闭包。[SDL_PushEvent](https://wiki.libsdl.org/SDL3/SDL_PushEvent) 允许跨线程调用。唤醒失败时保留已入队任务并用有限等待兜底，不重复执行。关闭平台前先停止接受新通知，再等待正在调用 SDL 的投递者退出。

##### 4.3 跨线程帧交付

原型阶段在 UI 线程同步调用官方渲染后端，确认窗口和视觉行为。进入异步阶段后使用由 MKUI 持有的 `FramePacket`。

| 字段 | 内容 |
|---|---|
| 目标 | `WindowId`、窗口代次、交换链尺寸代次、帧序号 |
| 几何 | 顶点、索引、绘制顺序、偏移量、剪裁矩形、显示原点、逻辑尺寸和 framebuffer scale |
| 资源 | 稳定纹理 ID、纹理版本、上传依赖、持有到 GPU 完成的资源引用 |
| 命令 | 普通绘制、状态重置以及明确支持的自定义命令。禁止跨线程转交未知回调和用户裸指针 |
| 时间 | 输入、构建、发布、取走、提交和呈现请求时间戳 |

在[仓库版本](../../imgui/include/imgui.h#L406)和[目标版本 v1.93.1](https://github.com/ocornut/imgui/blob/v1.93.1/imgui.h#L417) 中，`GetDrawData()` 返回的数据仅在 `Render` 之后到下次 `NewFrame` 前有效。只复制 `ImDrawData*` 或浅拷贝列表会留下失效引用。录制线程不得调用依赖当前 ImGuiContext 的函数。

快照发布前检查自定义绘制回调。本项目用到的命令逐项实现等效处理，未支持的回调在开发阶段明确报出窗口和命令类型，保持该场景在已验证的同步路径。不能直接忽略回调。纹理表独立维护有序的创建、更新和回收操作，快照引用具体版本。没有可用的帧槽时保留最新帧，工作线程等待通知，主线程仍可继续处理输入。

<a id="platform"></a>

#### 5. SDL3 平台接入

##### 5.1 平台与渲染职责

SDL3 管理原生窗口、输入、显示器、剪贴板、拖放、文本输入和平台事件。Vulkan 直接管理图形设备、纹理和呈现。本方案没有额外引入 `SDL_Renderer` 或 `SDL_GPU`。Dear ImGui 继续生成 UI 绘制数据，MKUI 保留布局和控件。公开模块签名不出现 `SDL_Window*`、`VkDevice` 或 `ImDrawData*`。

| 原职责 | 新路径 | 必查行为 |
|---|---|---|
| GLFW 初始化与等待 | 由一次引擎初始化管理 SDL 视频子系统，`SDL_WaitEventTimeout` 加 `SDL_PollEvent` | 无输入时不忙等，唤醒不会遗漏首事件。[等待接口](https://wiki.libsdl.org/SDL3/SDL_WaitEventTimeout) |
| 原生窗口与定位 | `SDL_CreateWindow`，Vulkan 路径带 `SDL_WINDOW_VULKAN`，需要时启用高像素密度和可调整大小 | 窗口标题、工作区、恢复布局、最大化、最小尺寸 |
| 输入路由 | [SDL_GetWindowFromEvent](https://wiki.libsdl.org/SDL3/SDL_GetWindowFromEvent) 或事件自带窗口 ID 映射到有效实例 | 先选定对应 ImGuiContext，再处理事件。全局退出、显示器和设备变更另行分发 |
| 中文输入 | 当前有焦点的窗口独占文本输入，依据文本框位置设置 [输入区域](https://wiki.libsdl.org/SDL3/SDL_SetTextInputArea) | 中文组合、候选框、跨窗口焦点、剪贴板。平台后端与 MKUI 必须只有一方负责启停输入法 |
| DPI | 布局用窗口坐标，交换链用实际像素，跨屏分别处理显示缩放和像素尺寸变化 | 用 `SDL_GetWindowSizeInPixels` 获取像素大小，不能重复乘 DPI。[SDL 高 DPI 约定](https://wiki.libsdl.org/SDL3/README-highdpi) |
| 关闭与隐藏 | 由引擎区分关闭请求、拒绝、隐藏和销毁。按需求使用 [SDL_SetWindowParent](https://wiki.libsdl.org/SDL3/SDL_SetWindowParent) | 创建时传入父 ID，检查器在 `onCloseRequest` 返回 `Hide`。原生父子关系不能导致平台提前销毁仍在使用的表面 |
| 文件选择 | 保留现有 `FileDialog` 外部语义，平台适配 [SDL 文件对话框](https://wiki.libsdl.org/SDL3/SDL_ShowOpenFileDialog) | 发起操作在主线程，回调可能来自其他线程。复制路径后投递，区分取消和失败 |
| 原生服务 | [SDL 窗口属性](https://wiki.libsdl.org/SDL3/SDL_GetWindowProperties) 提供 Windows 的 HWND | `nativeWindowHandle()` 的 Windows 语义保留。文件管理器选中、崩溃诊断和系统特性留在各自平台实现 |

##### 5.2 双窗口输入是首要风险

目标版本 [v1.93.1 的 SDL3 后端](https://github.com/ocornut/imgui/blob/v1.93.1/backends/imgui_impl_sdl3.cpp#L139-L142) 仍明确提示多上下文测试不足，光标和手柄等共享资源可能处理错误。首版保留 MKUI 每窗口一个 ImGuiContext 的语义，由引擎管理跨窗口的输入归属。升级后仍须通过下列双窗口验收。

1. 先验证同一 UI 线程中两个窗口分别持有上下文。事件仅交给相应窗口，退出当前事件处理后恢复上下文。鼠标捕获、系统光标、游戏手柄和 IME 的全局操作由当前有效的输入所有者安排。
2. 测试在 A 中输入中文时移到 B、拖动跨边界并松开、子窗隐藏后焦点恢复、关闭 B 后 A 的输入持续可用。记录 `SDL_WindowID → WindowId → ImGuiContext`，不记录用户输入正文。
3. 若官方后端无法保证这些行为，停止扩大迁移。在项目内实现小型 SDL3 输入适配层，统一驱动每个上下文的 ImGui IO，避免与官方事件处理重复。另一条选择是单上下文多视口，但会改变现有按窗口设置字体、主题、刷新节拍和焦点的语义，需单独评估。

##### 5.3 有没有适配多个窗口的 ImGui 版本

**有现成的 SDL3 + Vulkan 多窗口示例。要先决定几个窗口是否共用一个 ImGuiContext。** 在核对过的官方版本中，尚未看到支持多个独立上下文的风险提示被移除。

| 核对范围 | 结论 |
|---|---|
| [v1.92.9b](https://github.com/ocornut/imgui/blob/v1.92.9b/backends/imgui_impl_sdl3.cpp#L139-L142) | 升级前的仓库版本。上游同版 SDL3 后端有多上下文限制 |
| [v1.93.1](https://github.com/ocornut/imgui/blob/v1.93.1/backends/imgui_impl_sdl3.cpp#L139-L142) | 本方案选用的非 docking 稳定版。核心和两组后端统一到此标签，多上下文限制仍存在 |
| [v1.93.1-docking 多窗口示例](https://github.com/ocornut/imgui/blob/v1.93.1-docking/examples/example_sdl3_vulkan/main.cpp) | 可用 `ImGuiConfigFlags_ViewportsEnable` 使单一上下文管理多个平台视口。该分支[仍有多上下文提示](https://github.com/ocornut/imgui/blob/v1.93.1-docking/backends/imgui_impl_sdl3.cpp)，仅作为备选路线 |
| [master](https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdl3.cpp) 和 [docking](https://github.com/ocornut/imgui/blob/docking/backends/imgui_impl_sdl3.cpp) | 本次查阅时也保留提示。开发分支会变化，实际引入时应固定版本 |

如果 A、B、C 必须分别持有独立的 UI 状态、独立帧循环和原生窗口生命周期，优先保留多上下文，验证第 5.2 节的输入适配。若 B、C 只是同一工作台可拖出主窗的面板，优先试验同版本 docking 的多视口模式，保留 MKUI 独立控制业务模块的能力。后者需要让平台视口创建和销毁归同一方管理，不能让 Engine 与 ImGui 重复创建同一个窗口。两条路线都不要求把 ImGui API 分发到多个线程。

<a id="vulkan"></a>

#### 6. Vulkan 渲染设计

##### 6.1 设备和交换链

1. 主线程初始化 SDL3，创建首个 Vulkan 窗口，或显式加载 Vulkan 支持。通过 [SDL_Vulkan_GetInstanceExtensions](https://wiki.libsdl.org/SDL3/SDL_Vulkan_GetInstanceExtensions) 取得系统要求的实例扩展，建立 VkInstance。用 [SDL_Vulkan_CreateSurface](https://wiki.libsdl.org/SDL3/SDL_Vulkan_CreateSurface) 为每个原生窗口建立表面。
2. 根据已知表面选择物理设备、图形队列和呈现队列，启用 `VK_KHR_swapchain`。倾向同一队列族。若不同，明确选择并发共享或队列族所有权转移。原型用基础 Render Pass 和 `vkQueueSubmit`，不为了示例强制提高设备要求。
3. 每个新表面单独检查 [呈现支持](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceSurfaceSupportKHR.html)、格式、色彩空间、像素范围、图像数量及呈现模式。若现有设备和队列不支持该表面，创建本窗口失败并释放其半成品，其他窗口继续工作。
4. 每窗口独立创建交换链，起始采用 FIFO 作为同步显示基准，图像数根据表面能力决定。`setVsync(false)` 对应的实际模式依据可用能力选择并记录，必须向调用方说明是否真的启用目标模式。
5. 每轮只考虑到期且资源可用的窗口。一个窗口最小化、交换链失效或没有可用图像时跳过它，其他窗口继续调度。

##### 6.2 资源分配和同步

| 作用域 | 持有对象 | 复用条件 |
|---|---|---|
| 引擎设备 | Instance、Device、队列、着色器、按格式缓存的管线、纹理目录 | 所有引用方退出后统一释放 |
| 每窗口与尺寸代次 | Surface、Swapchain、图像视图、当前有效像素尺寸 | 旧代完成渲染及呈现相关依赖后再回收 |
| 每个在途帧槽 | 命令缓冲、可用图像信号量、提交 Fence、顶点与索引上传区域 | 此槽的提交完成后复用。双槽为原型起点 |
| 每张交换链图像 | 用于呈现等待的二值信号量及图像占用记录 | 再次获得该图像并满足获取同步后复用 |
| 每录制线程与在途帧 | 命令池、必要的描述符分配池 | 对应命令不再执行且无人录制时重置 |

**特别注意**　提交 Fence 完成不能证明呈现已不再使用某个信号量。呈现等待信号量按交换链图像索引分配，不能简单按帧序号轮转。[Khronos 信号量复用指南](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html)

~~~text
选中一个已有待绘制快照的窗口
  → 排除关闭、隐藏、零尺寸与过期代次
  → 选择空闲帧槽，忙则让其他窗口先做
  → 尝试取图，耗时上限为零或可控短时
  → 确认纹理依赖及帧资源，录制对应该图像的命令
  → 即将提交时才重置 Fence
  → 提交，等待取图信号量，发出该图像的呈现信号量
  → 发起呈现，记录结果和完成条件
~~~

零超时取图可返回 `VK_NOT_READY`。调度器设置重试时间或等待已有完成通知，避免空转。成功取图后不允许因“又来了新快照”直接遗弃同步对象。需走完这次提交、受支持的图像释放流程或受控的交换链回收路径。若提交失败，标记帧槽异常，不能继续等待永远不会发信号的 Fence。[Vulkan 窗口系统规范](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html)

多线程版本中，每线程使用自己的命令池。普通队列的提交与呈现由单一负责人串行访问，工作线程不能自行向共享队列提交。[Khronos 多线程指南](https://docs.vulkan.org/guide/latest/threading.html) 明确区分 CPU 录制并行与 GPU 同步。[vkQueuePresentKHR](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html) 仍可能阻塞。共享提交线程保护了 UI 线程响应，但不能保证所有窗口 GPU 呈现完全互不干扰。测到提交阻塞后，再评估额外队列及平台支持情况。

##### 6.3 Dear ImGui、字体和纹理

**同步原型**　使用 [v1.93.1 的 SDL3 + Vulkan 示例](https://github.com/ocornut/imgui/blob/v1.93.1/examples/example_sdl3_vulkan/main.cpp#L410-L429) 核对初始化。按实际实例版本填写 `ApiVersion`，通过 `PipelineInfoMain` 传入渲染通道等参数。若自建描述符池，按[同版示例](https://github.com/ocornut/imgui/blob/v1.93.1/examples/example_sdl3_vulkan/main.cpp#L184-L200) 分别预留采样图像和采样器容量，并计入多个字体图集与用户纹理。

在 UI 线程切换到目标上下文后验证图像、字体、裁剪和 DPI。官方后端会[读取当前 ImGui 上下文](https://github.com/ocornut/imgui/blob/v1.93.1/backends/imgui_impl_vulkan.cpp#L459-L462)，[部分纹理上传还会等待队列空闲](https://github.com/ocornut/imgui/blob/v1.93.1/backends/imgui_impl_vulkan.cpp#L953-L968)。不能把它的 `RenderDrawData` 原样放进多个工作线程。

**异步目标**　由 MKUI 维护一份读取 `FramePacket` 的 Vulkan 录制器，保留同步原型作对照。CPU 侧在原上下文仍有效时提取字体图集创建、更新、销毁请求，复制需要的像素区域。渲染线程安排上传，使用显式同步保证采样发生在更新之后。旧快照仍使用旧纹理时，保留对应版本直到引用它的提交全部完成。

[TextureHandle](../../imgui_mk/modules/types.cppm) 保持整数形式的逻辑句柄，对应资源表中的槽位和代次。同步原型解析到官方后端所需描述符，异步录制器解析到自己的纹理版本。图像控件、画布和 [几何缓存回放](../../imgui_mk/src/widget_support.cpp#L270) 统一走解析入口。缓存键在字体图集替换、纹理代次变化及设备重建时失效。迁移前排查应用是否把外部 OpenGL 名称直接传给 `TextureHandle`，此用法需要显式导入或重新上传。

##### 6.4 异常、重建和关闭

| 情况 | 处理 |
|---|---|
| 最小化、像素宽高为零 | 暂停取图，继续收取任务。恢复后读取真实像素尺寸，生成新帧 |
| 高频拉伸、跨屏 | 合并重复尺寸通知，更新尺寸代次，丢弃未消费的旧尺寸绘制快照，只有该窗口重建 |
| `VK_ERROR_OUT_OF_DATE_KHR` | 停用失效交换链并重新查询表面能力，取图失败时不重置提交 Fence |
| `VK_SUBOPTIMAL_KHR` | 已取到图像时先处理完相应同步，再安排重建 |
| `VK_ERROR_SURFACE_LOST_KHR` | 暂停该窗口，清理旧引用，在平台线程重建表面，重新检查呈现支持 |
| `VK_ERROR_DEVICE_LOST` | 停止提交并使本设备资源代次失效，保存诊断。首版有序退出受影响的渲染域，不重放训练命令，不承诺透明恢复 |

优先用可用且已启用的 swapchain maintenance1 呈现 Fence 回收呈现资源。若目标平台没有该能力，重建时按 [Khronos 的交换链重建样例](https://docs.vulkan.org/samples/latest/samples/api/swapchain_recreation/README.html) 追踪获取与呈现历史，推迟释放旧代。连续重建须合并并限制待回收代数。无扩展的最终关闭需单列平台验证，普通提交 Fence 或 `WaitIdle` 都不足以单独证明呈现释放，见 [Khronos 的关闭说明](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html)。没有可信释放方案的平台不能宣称异步路径通过验收。

**关闭次序**　先确认用户允许关闭，再标记 Closing、关闭投递入口并取消未开始的任务。停止生成新帧，退出正在执行的回调和树遍历。解除外部订阅，从子到父执行清理钩子，提交需要释放的资源记录。渲染负责人收回在途帧、销毁当前和待回收交换链。主线程收到回执后在有效上下文中完成相应后端收尾，释放 ImGui 上下文和表面，再销毁 SDL 窗口和引擎拥有的视图，最后回收注册槽。若有原生父子关系，先等子窗完成。最后一个窗口退出时再销毁共享设备、实例与 SDL 平台。遵循 [SDL 的表面销毁顺序](https://wiki.libsdl.org/SDL3/SDL_Vulkan_DestroySurface)，渲染与平台两端不能互相同步等待。

<a id="migration"></a>

#### 7. 工程迁移与回退

##### 7.1 仓库改动地图

下表列出涉及的模块和实现职责。迁移坚持单一后端组合构建，同一份程序只启动一种平台后端。

| 已有位置 | 迁移工作 |
|---|---|
| [window.cppm](../../imgui_mk/modules/window.cppm) | 保留现有公开窗口 API。抽出生产引擎核心、窗口注册、独立节拍和生命周期派发。保留假窗口测试注入点 |
| [engine.cpp](../../imgui_mk/src/engine.cpp)、[ui_queue.cpp](../../imgui_mk/src/ui_queue.cpp) | 拆分平台等待、时钟和唤醒，保留 UI 任务队列。SDL 事件改为带窗口归属的路由 |
| [window_impl.cpp](../../imgui_mk/src/window_impl.cpp) | 将原生窗口、DPI、IME、输入和窗口位置放进平台实现。将 [GL 提交与交换](../../imgui_mk/src/window_impl.cpp#L783) 移出 UI 构建阶段，明确渲染快照边界 |
| [style.cpp](../../imgui_mk/src/style.cpp)、[fonts.cpp](../../imgui_mk/src/fonts.cpp) | 去掉 GLFW 显示器依赖。按窗口处理主题、字体和缩放，字形缓存与字体提供器留在 UI 线程 |
| [texture.cpp](../../imgui_mk/src/texture.cpp)、[backend_widgets.cpp](../../imgui_mk/src/backend_widgets.cpp)、[controls_display_local.cpp](../../imgui_mk/src/controls_display_local.cpp)、[widget_support.cpp](../../imgui_mk/src/widget_support.cpp) | 收敛 GL 纹理名与 ImTextureID 转换，给普通图片、占位纹理、字体和缓存回放提供统一解析 |
| [platform_impl.cpp](../../imgui_mk/src/platform_impl.cpp)、[controls_container_local.cpp](../../imgui_mk/src/controls_container_local.cpp) | 隔离 Windows Shell 与 COM 服务。SDL3 路径通过异步文件选择回调返回结果 |
| [原生控件模板](#widget-resources)、[layout.cppm](../../imgui_mk/modules/layout.cppm) 和 [Builder 工厂](#builder-resources) | 在控件实例上增加可选的类型化资源指针，调整别名、工厂和容器模板。沿用控件树的布局、访问和绘制协议 |
| [imgui/CMakeLists.txt](../../imgui/CMakeLists.txt)、[imgui_mk/CMakeLists.txt](../../imgui_mk/CMakeLists.txt) | 显式选择核心源和后端源，防止新旧后端被同时编译。公开分区仍显式列入 `MKUI_MODULE_FILES` |
| [根构建配置](../../CMakeLists.txt)、[安装包模板](../../cmake/mkuiConfig.cmake.in)、[测试配置](../../test/CMakeLists.txt)、[教程配置](../../tutorials/CMakeLists.txt) | 同步调整依赖、安装导出、测试夹具的 `glad` 链接、消费端路径和教程。保留现有 `Mk::mkui` 目标名称 |
| [Gallery 启动入口](../../apps/gallery/src/gallery_run.cpp)、[窗口连接](../../apps/gallery/modules/gallery_screen.cppm)、[定向验证](../../apps/gallery/modules/gallery_smoke.cppm) | 通过 `Mk::engine()` 管理主窗口与检查器，运行 `gallery --smoke` 验证 30 页绘制、主题消息和父子窗口退出 |

新增的实现单元包括 `platform_sdl3.cpp`、`window_registry.cpp`、`frame_packet.cpp`、`renderer_vulkan.cpp`、`vulkan_swapchain.cpp`。共享的数据定义留在私有头文件中。避免把 SDL、ImGui 或 Vulkan 头带入模块公开接口。

<a id="dependencies"></a>

##### 7.2 依赖与 ImGui 源码升级

首版面向 Windows x64 Release，沿用 C++23、`import std`、CMake 4.5+、MSVC、Ninja 和静态 CRT `/MT`。依赖分工如下。

| 依赖 | 选定版本或来源 | 接入方式与当前状态 |
|---|---|---|
| Dear ImGui | [v1.93.1 稳定版](https://github.com/ocornut/imgui/releases/tag/v1.93.1)，非 docking | **源码依赖，已同步**。保留仓库内的 `imgui` 静态目标，与 MKUI 一起编译，无需单独安装 ImGui |
| SDL3 | [3.4.22 官方源码包](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) | 使用 `SDL3::SDL3-static`，启用 Vulkan 支持。SDL3 后端负责窗口、输入和表面创建 |
| Vulkan | Vulkan SDK 1.4.363.1 Core | 使用 `Vulkan::Vulkan` 提供的头文件和导入库 `vulkan-1.lib`。由 MKUI 管理设备和交换链，运行时依赖系统加载器与显卡驱动 |
| [Volk](https://github.com/zeux/volk#basic-usage) | 首版不引入 | 若以后需要动态加载或设备级函数表，将 `volk.h` 和 `volk.c` 随项目引入，编译一次 `volk.c`，同步切换引擎和 ImGui 后端的函数加载方式 |
| [VMA](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/quick_start.html) | 首版不引入 | 自有录制器需要显存分块、复用或统计时再引入 `vk_mem_alloc.h`，只在一个 C++ 实现文件中定义 `VMA_IMPLEMENTATION` 后包含该头文件 |

###### 7.2.1 ImGui 源码清单

从 [ocornut/imgui 的 v1.93.1 标签](https://github.com/ocornut/imgui/tree/v1.93.1) 取同一份源码，保留现有 `imgui/include/`、`imgui/src/` 布局。P0.1 同步下表前三项，P2 再加入最后一项。每次构建的核心、头文件与后端必须来自同一标签。

| 步骤 | 上游文件 | 项目内处理 |
|---|---|---|
| 先升级核心 | `imgui.h`、`imgui_internal.h`、`imstb_rectpack.h`、`imstb_textedit.h`、`imstb_truetype.h` | 同步到 `imgui/include/`。单独比较并合并本地 [imconfig.h](../../imgui/include/imconfig.h)，所有编译单元使用同一配置 |
| 同步核心实现 | `imgui.cpp`、`imgui_draw.cpp`、`imgui_tables.cpp`、`imgui_widgets.cpp`、`imgui_demo.cpp` | 同步到 `imgui/src/`，保留上游 [LICENSE.txt](https://github.com/ocornut/imgui/blob/v1.93.1/LICENSE.txt) 并记录标签 |
| 同步现有后端 | `backends/imgui_impl_glfw.{h,cpp}`、`imgui_impl_opengl3.{h,cpp}`、`imgui_impl_opengl3_loader.h` | 头文件和实现分别放进上述目录。继续使用 GLFW/OpenGL3，先确认升级本身的影响 |
| 再引入新后端 | `backends/imgui_impl_sdl3.{h,cpp}`、`imgui_impl_vulkan.{h,cpp}` | 在 [imgui/CMakeLists.txt](../../imgui/CMakeLists.txt) 改为显式选择源文件后加入，仅在 `SDL3_VULKAN` 组合下编译 |

升级时对照 [1.93.0 的绘制变化](https://github.com/ocornut/imgui/releases/tag/v1.93.0) 和 [1.93.1 的旧接口清理](https://github.com/ocornut/imgui/blob/v1.93.1/docs/CHANGELOG.txt#L44-L66)，在 MKUI 封装层完成适配。

- [backend_draw.cpp](../../imgui_mk/src/backend_draw.cpp#L154-L175) 中的 `AddLine` 需复核半像素偏移，`PathStroke` 按 `(color, thickness, flags)` 顺序传参。对比细线、圆角边框、闭合路径和波形，避免对所有坐标统一补偿。
- 核对颜色、样式和输入映射，检查旧剪贴板回调、内部结构访问、[字体](../../imgui_mk/src/fonts.cpp)与[绘制缓存](../../imgui_mk/src/widget_support.cpp)的兼容性。验收覆盖中文输入、字形增量上传、图片裁剪和多种 DPI。
- 若升级引入回归，先在原后端复现。需要回退时，把核心、配置、后端和对应的 MKUI 适配一起退回 1.92.9b 基线，避免只换头文件或单个后端。

###### 7.2.2 选择后端和导出依赖

`MKUI_BACKEND` 选择后端，迁移期默认 `GLFW_OPENGL3`。每次构建只解析选定组合的依赖。下方片段用于 `SDL3_VULKAN` 分支，采用 [SDL 官方静态目标](https://wiki.libsdl.org/SDL3/README-cmake) 和 [CMake FindVulkan](https://cmake.org/cmake/help/latest/module/FindVulkan.html)。

~~~cmake
find_package(SDL3 3.4.22 CONFIG REQUIRED COMPONENTS SDL3-static)
find_package(Vulkan REQUIRED)

target_link_libraries(imgui PRIVATE SDL3::SDL3-static Vulkan::Vulkan)
target_link_libraries(imgui_mk PRIVATE SDL3::SDL3-static Vulkan::Vulkan)
~~~

- 在 [mkuiConfig.cmake.in](../../cmake/mkuiConfig.cmake.in) 中按产出组合导出依赖。SDL3 组合在导入 `mkuiTargets.cmake` 前调用 `find_dependency(SDL3 3.4.22 CONFIG COMPONENTS SDL3-static)` 和 `find_dependency(Vulkan)`，不再查找或导出 GLFW、GLAD 和 OpenGL3 后端。本机路径只通过配置参数传入。
- Vulkan 使用同一套系统加载器。初始化 SDL 视频子系统后，在创建 Vulkan 窗口前调用 [SDL_Vulkan_LoadLibrary(nullptr)](https://wiki.libsdl.org/SDL3/SDL_Vulkan_LoadLibrary)。成功取得的这份引用在设备、实例和窗口都释放后再配对[卸载](https://wiki.libsdl.org/SDL3/SDL_Vulkan_UnloadLibrary)。
- 异步录制器放在 MKUI 自有实现中。自有 Vulkan 着色器保留可追溯的 SPIR-V 产物与构建规则。

##### 7.3 分阶段交付

| 阶段 | 实施内容 | 通过条件与后续选择 |
|---|---|---|
| P0 现状基线 | 现有 GLFW 路径分开统计 UI 构建、绘制调用和 `glfwSwapBuffers`。记录双窗口输入到呈现请求延迟 | 明确瓶颈落在 UI 构建、提交还是等待。保留原数据作对照 |
| P0.1 ImGui 源码升级 | 保持 GLFW/OpenGL3 和窗口调度不变，按第 7.2.1 节同步到 v1.93.1，适配 MKUI 调用 | 与 P0 对比绘制、输入和缓存行为。通过后将同版 GLFW 路径作为后续迁移对照 |
| P1 调度和生命周期 | 旧后端内拆开窗口帧上限、实例代次、延迟关闭与投递。统一通过 `Mk::engine()` 创建窗口 | 两个窗口在不同帧率下独立唤醒。若此阶段已解决主要等待问题，仍可为了跨平台推进 SDL3 |
| P2 SDL3 + Vulkan 同步双窗口 | 验证输入、两个 Surface、字体、图像、尺寸变化、隐藏恢复和子窗关闭 | 多上下文输入或资源释放不通过时，优先处理平台适配。保留旧组合用于正常开发 |
| P3 独立渲染 | 建立 `FramePacket` 与纹理版本。一个渲染线程轮转消费所有窗口，UI 线程不再等待每次呈现 | 与 P2 比较输入延迟、快照成本、CPU、显存、闪烁和退出行为。未改善时保留同步方案并调查具体瓶颈 |
| P4 可选并行录制 | 实测录制占用显著时，按任务拆分独立命令池和每窗口录制。队列提交仍由单一负责人执行 | 只有在代表性负载中获得可重复收益且未引入输入延迟和资源回归才启用 |
| P5 独立 UI 改造 | 接入引擎建树，先给原生控件增加可选资源模板参数，再由链式 Builder 转发类型并接入应用消息 | 确认无资源声明兼容，两个训练窗口的状态和操作互不干扰 |
| P6 平台交付 | Windows 验收后推进 Linux，再评估 macOS，分别完成工具链、安装包和真实窗口验证 | 每个平台单独标记支持状态，切默认后端和移除旧后端分两次决策 |

**回退规则**　新后端问题退回原有构建组合，异步问题先缩小到同步双窗口复现。平台变更与公开控件模板变更不放进同一批提交。不得在某个窗口建窗失败时静默替整个进程切换后端。旧路径移除前先核对 SDK 导出、教程、Gallery、现有应用的纹理和窗口兼容性。

##### 7.4 跨平台交付范围

| 平台 | 建议优先级 | 单独需要验收的项目 |
|---|---|---|
| Windows x64 | 首期 | MSVC 模块、中文 IME、双屏 DPI、窗口位置保存、Win32 句柄、原生文件操作、Vulkan 驱动 |
| Linux | 第二期 | C++23 命名模块与标准库可用性，Wayland、X11、中文字体、输入法、文件选择和窗口定位限制 |
| macOS | 单独评估 | C++ 模块工具链、应用包、Retina、Metal 上的 Vulkan 实现、设备扩展和交换链能力。依据 [Khronos 移植说明](https://www.vulkan.org/porting) 选择适用实现 |
| Android、iOS | 当前不承诺 | 应用前后台、表面反复创建、触摸和软键盘需要独立设计 |

[SDL 官方平台覆盖](https://www.libsdl.org/) 说明底层库可用的平台。MKUI 的模块工具链、系统集成、字库、应用插件和渲染行为仍需逐平台验证。

<a id="acceptance"></a>

#### 8. 验收计划与决策指标

##### 8.1 第一份可交付原型

一个可执行目标即可。窗口 A 放中文输入框、按钮、状态计数和一张图片。窗口 B 连续绘制可重复生成的波形，支持调整帧上限、缩放、隐藏、重开。第三个逻辑任务从后台发布进度与最终结果。先排除真实训练耗时和磁盘波动，再用实际工作台复核。

| 操作 | 预期结果 |
|---|---|
| A 按需刷新、B 以不同节拍播放，反复在 A 输入中文 | 文字和候选框留在有焦点的窗口，拖动和按键不串窗，A 不受 B 的低帧上限限制 |
| B 在不同 DPI 显示器间拖动、最大化、快速拉伸 | 无旧尺寸帧覆盖新帧、无剪裁错位和重复字号缩放，A 仍能交互 |
| 所有窗口最小化后后台任务完成 | 状态在无绘制时通过 UI 线程更新，恢复后第一帧显示最新结果 |
| B 关闭再同名重开，旧任务迟到 | 原端点失效，旧操作绝不落到新实例。隐藏和真正关闭可区分 |
| 在自身按钮回调里关闭 B，或在 B 提交期间关闭 A | 已进入回调安全返回，不再次绘制失效对象。从属窗先收尾，独立窗口不受影响 |
| A、B 分别更换字体、加入新汉字、更新图像、删除纹理 | 无字形错乱、悬空描述符、旧纹理访问和 GPU 验证错误 |
| 持续拖动、模拟某窗口取图暂不可用、循环创建与关闭 | 其他窗口能继续调度。待回收交换链、在途帧和消息积压有界，停止操作后回落 |
| 在未装 GLFW 和 GLAD 的独立消费配置下使用新包 | 仅凭公开模块、`Mk::mkui` 及新后端声明依赖即可构建和启动窗口 |

##### 8.2 量化比较

1. 统一硬件、驱动、系统显示缩放、窗口像素尺寸、屏幕刷新率、VSync 模式和 Release 配置。先比较 P0 与 P0.1，单独记录 ImGui 升级的影响。随后固定 ImGui 版本比较 P0.1、P1、P2、P3，最后才比较 P4。每一组有单窗口与双窗口两档。
2. 建议预热 10 秒，采集 60 秒，重复三轮。分别记录中位数、P95、P99 和样本数。性能采样与 Vulkan 验证层检查分开。数字是实验建议，当前没有实测结果。
3. 每窗口记录 `输入收到 → UI 回调 → 布局与 ImGui → 快照发布 → 取图 → 录制 → 提交 → Present 返回`。能获取真实显示时间时再记录显示延迟，不能将 Present 返回当作屏幕显示时间。
4. 同时记录主线程最长停顿、空闲唤醒次数、任务等待时间、快照字节数与被替换帧数、交换链重建次数、CPU 和显存峰值、退出后仍存活的资源数。
5. **功能底线**　上述场景无跨窗误投、悬空引用、输入丢失、死锁、崩溃和未解决的 Vulkan 验证错误。有效点击和最终结果不得因绘制帧合并而丢失。
6. **性能决策**　优先看 A 的输入延迟和主线程最长停顿。P3 若只提高 B 的平均 FPS，却增加 A 的输入等待、空闲占用或显存无界增长，不切换默认。只有录制确实位于关键路径时才做 P4。阈值根据 P0.1 和 P1 的波动及工作台的交互目标确定。

##### 8.3 对应仓库的增量验证范围

- 原生控件检查旧 `Button<Id, Click>`、`InputText<Id, N>`、`VBox<Id, Children...>` 的构造、大小和路径访问。带资源版本检查只读限定、空指针、同窗共享、双窗隔离、换绑后回调读取新对象，以及解除挂载后无悬空访问。对比 Builder 和手写树的最终类型。
- 消息与调度优先覆盖 [Wg2Post](../../test/wg2_window_post_test.cpp) 的批次、唤醒失败和限帧场景，以及 [Wg2PostNative](../../test/wg2_window_post_native_test.cpp) 的隐藏、父子窗取消、复制句柄和晚到任务。当前原生套件在 [测试配置](../../test/CMakeLists.txt) 里仅对 Windows 注册，其他平台需要同义用例。
- 生命周期和布局按改动选择 [窗口入口与 Builder](../../test/wg2_builder_test.cpp)、[窗口布局](../../test/wg2_window_layout_test.cpp) 和新增的树遍历用例。用虚拟时钟覆盖慢窗口、到期顺序和无输入空闲。
- 真实窗口原型与离线单元测试分开。实现完成后按项目授权分别安排受影响目标的编译、定向测试与实际窗口验证。构建使用仓库 `build/` 下的兼容构建树，保持 Visual Studio 的 `out/` 隔离。

<a id="source-windows-sdk"></a>

#### 附录 A. Windows x64 开发环境

##### A.1 本机 SDL3 与 Vulkan

| 项目 | 路径或配置 |
|---|---|
| [SDL3 源码包](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) | `SDL3-3.4.22.tar.gz`，SHA-256 为 `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427` |
| 源码与构建缓存 | `<SDL3_SOURCE>`，构建子目录 `build\msvc-release` |
| 编译配置 | MSVC x64、Ninja、Release、`/MT`，`SDL_STATIC=ON`、`SDL_SHARED=OFF`、`SDL_VULKAN=ON` |
| 静态库 | `<SDL3_PREFIX>\lib\SDL3-static.lib` |
| CMake 包 | `<SDL3_PREFIX>\cmake\SDL3Config.cmake` |
| Vulkan SDK | `<VULKAN_SDK>`，包含 `Include\vulkan\vulkan.h` 和 `Lib\vulkan-1.lib` |

配置 MKUI 的 SDL3 组合时，可在本机传入 `-DSDL3_DIR=<SDL3_PREFIX>/cmake`。此静态包无需随应用分发 `SDL3.dll`。如需 Debug，另行编译匹配的 `/MTd` 包，避免混用 Release 运行库。

##### A.2 Vulkan SDK 安装与检查

**用途区分**　显卡驱动和 Vulkan 加载器负责运行。开发 C++ 程序还需要 Vulkan 头文件和链接库。机器上存在 `vulkan-1.dll` 或 `vulkaninfo.exe` 只能说明存在相应组件，不能证明 SDK 完整，也不能证明每块 GPU 都有可用的呈现能力。

1. 打开 [LunarG 官方下载页](https://vulkan.lunarg.com/sdk/home/#windows)，在 Windows 的 x64 栏选择 **SDK Installer**。文件名形如 `vulkansdk-windows-X64-<版本>.exe`。单独的 Runtime Installer 不包含完整开发环境。
2. 保留默认的 **Vulkan SDK Core** 和安装目录 `C:\VulkanSDK\<版本>`。首版不勾选 GLM、SDL、Volk、Shader Toolchain Debug Symbols、VMA 和 ARM64 交叉编译组件。SDL3 使用 A.1 的独立静态包。
3. 按 [LunarG 安装说明](https://vulkan.lunarg.com/doc/view/latest/windows/getting_started.html)，常规安装会设置系统级 `VULKAN_SDK` 并把 SDK 的 Bin 目录加到 PATH。安装完成后重开 PowerShell、Visual Studio 和运行 CMake 的宿主进程。通常无需手动再改 PATH。
4. 后续如需确认安装结果，可在新的 PowerShell 进程中查看以下文件。第一项应是 SDK 根目录，后两项应为 True。

~~~powershell
$env:VULKAN_SDK
Test-Path -LiteralPath "$env:VULKAN_SDK\Include\vulkan\vulkan.h"
Test-Path -LiteralPath "$env:VULKAN_SDK\Lib\vulkan-1.lib"
~~~

5. 在获准运行验证时，使用 SDK 的 `vulkaninfoSDK` 查看物理设备与 API 版本，使用 `vkcube` 观察基础呈现。独显与核显分别记录实际结果。SDK 安装版本与设备支持的 Vulkan 版本可以不同。MKUI 的双窗口、中文输入与异步释放仍需第 8 节的独立验收。

**验收边界**　自动验证入口见[测试说明](../../test/README.md)。真实输入法候选框、不同缩放显示器间拖动、无呈现栅栏的设备、长时间负载和第 8.2 节的对照数据仍需单独验收。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-ownership"></a>

### 5.2 窗口与统一 UI 树

<details><summary>展开历史记录 · 所有权、窗口创建和跨模块通信讨论稿</summary>

> **历史资料**　原文件 `docs/wg2/window-ownership-design.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

**设计草案，供评审。** 沿用全局 `Mk::engine()`、窗口 ID 和按窗口投递的队列。拟删除 `UiContext`，让业务模块只依赖自己用到的窗口或消息。文中的 `Mk::Sender<T>`、窗口构造参数和 `window.events()` 是拟议接口。

#### 1. 引擎如何保存统一的 UI 树（拟议设计）

以引擎为逻辑根，顶层窗口、子窗口、布局容器和控件都在一棵 UI 树里。每个已挂载节点只有一个直接父节点。窗口可以同时挂载多个布局和多个子窗口。每个窗口从自己的内容区开始独立布局、绘制和处理输入。

```text
Mk::engine()
├── 工作台 App                          窗口
│   ├── toolbar                         横向布局
│   │   └── save                        按钮
│   ├── root                            纵向布局
│   │   ├── open                        按钮
│   │   └── status                      标签
│   ├── 模型训练 Training               子窗口
│   │   ├── root                        纵向布局
│   │   │   └── finish                  按钮
│   │   └── 训练参数 Settings           孙窗口
│   └── 音频预览 Preview                子窗口
└── 日志 Log                            独立窗口
```

例如 `finish` 的直接父节点是训练窗口的 `root`，向上遇到的第一个窗口是 `Training`，再向上一层窗口才是 `App`。点击 `open` 显示训练窗口只是一次调用，不会把训练窗口挂到按钮下。向 `Log` 发消息也不会改变它的父节点。

**每条父子关系只保存一处。** 上图是遍历现有对象得到的结构。引擎无需再复制一份 `WindowNode { parent, children }` 表，也无需为每个静态控件分配一个堆节点。

| 从哪个节点往下走 | 直接子节点从哪里取得 |
|---|---|
| 引擎 | 从注册表中选出已发布且没有父窗口的实例。关闭中的窗口保留层级到完成卸载 |
| 窗口 | 读取窗口布局中已挂载的直接内容项，以及窗口实现中已有的直接子窗口 |
| 布局或组合控件 | 沿用 Builder 生成的 `children`、单个 `child`、组件的 `root` 或 `visitChildren()`，每个组件只选一条访问路径 |
| 叶控件 | 没有子节点 |

注册表保留窗口实例的所有权和 ID 查询。父窗口与子窗口沿用底层已存在的关联。统一的子节点访问接口按需读取这些记录，业务层无需维护树。向下遍历时，进入窗口即切换所属窗口 ID，退出时恢复上层 ID。需要在遍历之外查找所属窗口的组件，在挂载时记录该 ID，解绑时清空。不能把控件当前记录的无类型父地址直接转换成窗口。

**同一棵树按操作选择遍历范围。**

| 操作 | 遍历范围 |
|---|---|
| 查看完整 UI 层级 | 从引擎或任意节点向下展开，可跨越窗口 |
| 工作台布局、绘制、命中测试 | 处理 `toolbar` 和 `root`，遇到训练和预览窗口即停止。这两个窗口各自生成帧 |
| 挂载与解绑控件 | 每个窗口处理自己的全部直接内容项及其后代。子窗口由自己的挂载流程处理 |
| 关闭工作台 | 先关闭子窗口及其后代，再卸载工作台的控件。日志窗口继续运行 |

**与当前源码的差距。** 现有 `ScreenWindow::mount()` 从 `screen.root` 开始挂载，`window.addWidget()` 还可以登记额外布局。统一后应让所有直接内容项经过同一个挂载入口。为窗口借用的控件补充访问子节点和解绑的操作，中央项按对象身份去重。新增、移除和替换时同步更新父关系，每次挂载只初始化一次，每次移除只解绑一次。构造时已显式执行的业务初始化不再重放。

**所有权和访问权限**

| 保存的对象 | 是否延长目标窗口的生命周期 | 用途 |
|---|---|---|
| 引擎注册表中的 `unique_ptr<OwnedWindow>` | 是 | 拥有业务实例和原生窗口外壳 |
| `WindowId` | 否 | 标识注册槽和代次 |
| `WindowHandle<T>` | 否 | UI 线程上查找、显示、隐藏、申请关闭 |
| `Sender<Message>` | 否 | 任意线程投递一个指定类型的值 |
| `Mk::window&` | 否 | 业务实例在自身生命周期内借用所属窗口 |

底层沿用父窗口持有子窗口实现、子窗口弱引用父窗口实现的结构。业务实例不持有对方的 `shared_ptr`。即使 A 和 B 双向通信，消息也不会阻止窗口释放。窗口实例拥有自己的控件成员，布局只借用控件，遍历时不对控件执行 `delete`。

##### 1.1 在创建时设置窗口层级

现有 `en.create<T>(标题, 父窗口ID, 宽, 高)` 的第二个参数指定**直接父窗口**。省略该参数或传入 `{}` 就创建一个独立的顶层窗口。宽高可省略。下面用五个窗口演示，具体窗口类由各业务模块提供。

```cpp
auto& en = Mk::engine();
auto app      = en.create<App>("工作台", {}, 1200, 800);
auto training = en.create<Training>("模型训练", app.id());
auto settings = en.create<Settings>("训练参数", training.id());
auto preview  = en.create<Preview>("音频预览", app.id());
auto log      = en.create<Log>("日志");
```

```text
工作台 app
├── 模型训练 training
│   └── 训练参数 settings
└── 音频预览 preview

日志 log
```

`training` 和 `preview` 的父 ID 相同，所以它们是兄弟窗口。`settings` 只需要知道 `training.id()`。若希望日志随工作台关闭，把最后一行改成 `en.create<Log>("日志", app.id())` 即可。消息连接无需改动。

创建顺序遵循先父后子。父窗口的 `create` 返回后，父 ID 才可用于创建子窗口。也可以等用户点击按钮时再创建。引擎在 UI 线程检查父 ID，父窗口无效或正在关闭时拒绝创建。已挂载的窗口不提供运行时换父接口。

##### 1.2 让层级直接体现在代码里（拟议接口）

为了让调用处直接读出父子关系，建议在 `WindowHandle<T>` 上提供 `createChild`。它把本句柄的 ID 传给现有 `engine().create`，注册和生命周期仍由引擎统一处理。下面与上一节等价，两种写法选一种即可。

```cpp
auto& en = Mk::engine();
auto app      = en.create<App>("工作台", {}, 1200, 800);
auto training = app.createChild<Training>("模型训练");
auto settings = training.createChild<Settings>("训练参数");
auto preview  = app.createChild<Preview>("音频预览");
auto log      = en.create<Log>("日志");
```

空句柄或已失效的句柄调用 `createChild` 必须失败，避免把无效父 ID 当作顶层窗口标记。在入口统一创建各窗口时，父窗口和子窗口所在的业务模块无需互相导入。

##### 1.3 层级对显示和关闭的影响

| 操作 | 现有行为 |
|---|---|
| `training.hide()` | 只隐藏训练窗口。已显示的参数窗口仍可见，所有实例和消息队列保留 |
| `training.show()` | 只显示训练窗口，不改变参数窗口原有的显隐状态 |
| 用户点击训练窗口的关闭按钮 | 默认关闭训练及其子窗口。下节示例显式返回 `CloseAction::Hide`，因此只隐藏训练窗口 |
| 训练窗口确认关闭 | 先销毁参数窗口，再销毁训练窗口。工作台、预览和日志继续运行 |
| 工作台确认关闭 | 参数先于训练关闭，训练和预览均先于工作台关闭。子窗口的隐藏策略不会阻止父窗口整体关闭 |
| 工作台关闭后日志仍开着 | 日志是独立顶层窗口，仍可使用。`en.requestQuit()` 向所有窗口请求关闭，仍尊重各窗口的关闭策略 |

这里的层级管理窗口生命周期。它不保证子窗口始终置于父窗口上方，也不会自动阻止父窗口输入。需要模态对话框或原生窗口堆叠约束时，应单独指定这些行为。

#### 2. A、B、C 不互相导入

公共模块只定义跨窗口传输的值。各个窗口仅导入自己的依赖。只有组装窗口的入口需要知道具体窗口类型。

```text
main ──▶ app.main      ──▶ app.messages
     ├─▶ app.training  ──▶ app.messages
     └─▶ app.log       ──▶ app.messages
```

```cpp
export module app.messages;
import std;

export struct SetStatus { std::string text; };
export struct AppendLog { std::string text; };
```

以下片段省略各模块的导入和 Builder 布局函数。A 有一个打开训练窗口的按钮和一个状态标签，B 有一个完成按钮。

```cpp
// A 模块
struct App {
    decltype(mainUI())::Widget root{};
    std::function<void()> showTraining;

    explicit App(Mk::window& window) {
        mainUI().apply(root);
        window.setFrameLimit(60);
        root.at<"open">().setOnClick([this] {
            if (showTraining) showTraining();
        });
    }

    void onMessage(SetStatus msg) {
        root.at<"status">().text = std::move(msg.text);
    }
};

// B 模块
struct Training {
    decltype(trainingUI())::Widget root{};
    Mk::Sender<SetStatus> status;
    Mk::Sender<AppendLog> log;

    Training() {
        trainingUI().apply(root);
        root.at<"finish">().setOnClick([this] {
            (void)status.post({"训练完成"});
            (void)log.post({"训练任务已结束"});
        });
    }

    Mk::CloseAction onCloseRequest() const {
        return Mk::CloseAction::Hide;
    }
};

// C 模块
struct Log {
    decltype(logUI())::Widget root{};
    std::vector<std::string> lines;

    Log() { logUI().apply(root); }

    void onMessage(AppendLog msg) {
        lines.push_back(std::move(msg.text));
        root.at<"latest">().text = lines.back();
    }
};
```

由入口把发送端交给对应实例。这里 B 是 A 的子窗口，C 与 A、B 没有父子关系。

```cpp
int main() {
    auto& en = Mk::engine();
    auto a = en.create<App>("工作台");
    auto b = en.create<Training>("模型训练", a.id());
    auto c = en.create<Log>("日志");

    b.get()->status = a.endpoint<SetStatus>();
    b.get()->log = c.endpoint<AppendLog>();
    a.get()->showTraining = [b] { b.show(); };

    b.hide();
    a.show();
    c.show();
    return en.run();
}
```

这里选择让 B 点关闭时隐藏，以便 A 反复打开。业务上需要真正销毁 B 时，可以让入口在下一次点击时重新创建并接线。销毁后旧的句柄和发送端都不会自动指向新实例。独立窗口 C 按自己的关闭策略运行。

#### 3. 发送端如何避免循环

现有 `WindowEndpoint<Screen, Message>` 的类型带有接收窗口类型。改为由 `WindowHandle<Screen>::endpoint<Message>()` 构造一个仅公开消息类型的 `Sender<Message>`。具体的 `Screen` 留在入口实例化的派发函数中。

```cpp
template<class Message>
class Sender {
public:
    Sender() = default;
    [[nodiscard]] bool post(Message value) const noexcept;

private:
    WindowId id_{};
    UiPoster poster_{};  // 弱引用目标队列
    void (*deliver_)(WindowId, Message) = nullptr;
};
```

- 构造发送端时检查目标类是否支持 `onMessage(Message)`。派发函数用无捕获函数指针实现，只在 UI 线程按 ID 和类型查找目标。
- `post` 将 ID、派发函数和消息值放入队列。队列不捕获目标对象、发送端的 `this` 或控件地址。默认构造的发送端或已关闭的队列返回 `false`。
- 返回 `true` 表示入队成功。销毁窗口时取消未开始的任务。派发前再次检查代次和关闭状态。槽位复用后，旧消息无法写进新窗口。
- 后台服务只按值保存发送端。UI 线程上确实知道窗口类型的调用者仍可临时使用 `en.find<T>(id)`，不得将返回的裸指针带过异步边界。
- 防止对象泄漏和防止消息无限往返是两件事。例如 B 发出训练结果，A 更新标签后就结束。A 不应在处理结果时无条件向 B 再发一次开始命令。

#### 4. 删除 UiContext

| 需求 | 设计 |
|---|---|
| 普通窗口只构建 UI | 使用默认构造函数 |
| 需要设置本窗口帧率、快捷键等 | 构造函数直接接收 `Mk::window&`，由引擎传入 |
| 使用窗口内同步事件 | 通过 `window.events()` 访问该窗口的事件总线 |
| 组合控件需要触发窗口操作 | 窗口给控件绑定所需动作，例如 `onExit`，控件只调用该动作 |
| 跨窗口或后台通信 | 使用 `Sender<Message>` |

不提供全局“当前窗口”。同一控件类型可在多个窗口中使用，绑定取决于所属实例。组件需要订阅本窗口事件时，只传入所需的 `EventBus&` 或由窗口持有订阅并转发。

构造式写法可以把上面 A 的构造函数拆成两步。这里的 `initui`、`init` 都是普通成员函数，名称和调用顺序由窗口自己决定。

```cpp
explicit App(Mk::window& window) {
    initui();
    init(window);
}

void initui() {
    mainUI().apply(root);
}

void init(Mk::window& window) {
    window.setFrameLimit(60);
    root.at<"open">().setOnClick([this] {
        if (showTraining) showTraining();
    });
}
```

引擎优先使用接受 `Mk::window&` 的构造函数，否则使用默认构造函数。框架挂载已构造的树，完成内置组件装配，不再额外调用窗口的 `init()` 或重复应用布局。窗口在挂载成功后才发布到注册表。需要另一个窗口的动作由入口在创建完成后绑定。后台任务应在接线完成后启动。

迁移时需同时调整现有窗口的自动 `layout().apply(root)`、`init()` 调用和接收 `UiContext&` 的组件钩子。仅删除类型定义会导致依赖它的 Gallery、示例和控件编译失败。框架内部依然负责页面装配、挂载关系及资源解绑。

#### 5. 关闭和资源回收

1. 隐藏窗口保留数据、队列和句柄。确定关闭后，拒绝新消息和新的窗口查询，取消未开始的投递。
2. 沿父子关系关闭子窗口，等待已开始的 UI 回调退出。关闭 A 时先完成 B 的收尾，C 保持独立。
3. 在原生窗口和图形上下文仍有效时，解除控件挂载、事件订阅和窗口回调，回收依赖绘图上下文的资源。异步渲染按实际帧完成情况释放 GPU 资源。
4. 引擎移除注册项并销毁业务实例。普通成员和智能指针由 C++ 析构。控件的 `resource` 只是借用，不能由多个控件分别删除。

窗口内控件可以捕获同一实例的 `this`，前提是回调不会逃出该窗口的生命周期。跨窗口回调只按值捕获弱句柄或发送端。后台任务独立持有输入和发送端，不等待 UI 回调才能退出。

#### 6. 评审时可检查的场景

| 操作 | 预期 |
|---|---|
| 工作台挂载工具栏和中央布局，再创建训练窗口 | 完整 UI 树可见三者。工作台只为前两者分配布局空间，训练窗口独立绘制 |
| 同一中央项先由窗口登记，再由框架指定为中央项 | 树中只有一个节点，挂载、初始化和解绑各一次 |
| 移除工具栏或替换中央布局 | 旧节点解除父关系并退出遍历，其他布局和子窗口保持不变 |
| A 打开 B，B 同时通知 A 和 C | 两个窗口收到各自消息，三个模块无需互相导入 |
| B 隐藏后再次显示 | 原实例和数据保留，不重复注册回调 |
| 先销毁 C，再从 B 发送日志 | 向 C 投递失败，向 A 发送状态仍有效 |
| 销毁并重建同类型窗口，复用注册槽 | 旧 ID、旧句柄和旧消息无法操作新窗口 |
| 训练中关闭 A | B 先收尾，晚到消息不访问已释放的控件，C 保持独立 |
| 同时创建两个训练窗口 | 每个实例的状态、队列和所属窗口均独立 |

现有实现可对照 [引擎和端点](../../imgui_mk/modules/engine.cppm)、[注册表](../../imgui_mk/src/window_registry.cpp)、[父子窗口和关闭顺序](../../imgui_mk/src/window_impl.cpp) 以及 [按窗口投递的队列](../../imgui_mk/modules/window.cppm)。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-builder"></a>

### 5.3 链式 Builder

<details><summary>展开历史记录 · 类型推导、业务职责和原始示例应用页面</summary>

> **历史资料**　原文件 `docs/wg2/chain-builder-design.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

**实现入口**　`import mkui;` 已导出 [Mk::wg2::builder](../../imgui_mk/modules/builder.cppm)。应用使用 `namespace ui = Mk::wg2::builder;`，可直接参考[可编译计数器](../../examples/chain_counter/main.cpp)及[带资源的训练窗口](../../examples/workspace/main.cpp)。

**[阅读完整的单文件计数器示例](#source-counter)**　包括 `column`、`row`、`overlay`、`card`、`widget`、`label`、`button` 的定义及窗口入口。可先读应用层，再按需查看模板实现。

#### 1. 推荐结果

布局函数声明控件、排列方式和初始外观。MKUI 继续使用静态控件树。需要访问用户数据的控件可按[第 3.3 节](#builder-resources)声明资源类型。业务对象独立管理状态，具体的资源地址和事件在装配时连接。

~~~cpp
auto counterLayout() {
    using namespace ui;
    return column("root"_id)
        .margin(20)
        .spacing(12)
        .children(
            label("title"_id, "计数器"),
            label("value"_id, ""),
            row("buttons"_id)
                .margin(0)
                .spacing(8)
                .children(
                    button("add"_id,   "增加"),
                    button("sub"_id,   "减少"),
                    button("reset"_id, "重置")
                )
        );
}
~~~

控制器是唯一同时了解计数器视图和计数器模型的连接代码。没有独立状态时，用一个函数足够。

~~~cpp
void bindCounter(CounterView& view, CounterModel& model) {
    view.onAdd([&model] { model.add(); });
    view.onSub([&model] { model.sub(); });
    view.onReset([&model] { model.reset(); });
    view.bindValue([&model] { return model.value(); });
}
~~~

布局函数里没有模型、业务回调或对象捕获。控制器没有 `at<>` 路径、控件类型或字符串 ID。调整按钮所处的布局层级时，变更留在视图内。

| 变化 | 负责位置 | 其他代码保持稳定的原因 |
|---|---|---|
| 将按钮从横排改为竖排 | `counterLayout` | `buttons` 的 ID 与子项路径没变 |
| 将重置按钮移入页头 | 布局和 `CounterView::onReset` | 控制器仍调用 `view.onReset` |
| 将递增步长改为 5 | `CounterModel::add` | 模型拥有计数规则 |
| 数值改用本地化格式 | `CounterView::bindValue` | 模型继续返回数值 |
| 重置前需要业务确认 | 控制器协调视图，模型执行确认后的命令 | 按钮工厂仍只接收 ID 和文案 |

#### 2. 原始示例应用界面怎么迁移

##### 2.1 第一步保留完整树形和 ID

下方沿用业务项目已有的 `TickWidget`、`HeaderWidget`、`SidebarWidget`、`PageHost` 和 `StatusWidget` 类型。`ui` 取自配套示例，`mk` 是 `Mk::wg2` 的别名。`PageHost` 沿用原文已具名的具体控件类型。若项目直接使用框架模板，先取一个具体类型，例如 `using PageHost = mk::PageHost<"demoPages">;`。

~~~cpp
using ShellTick = TickWidget<mk::Id("demoShellTick")>;

auto demoLayout() {
    using namespace ui;

    return overlay("demoRoot"_id).children(
        widget<ShellTick>(),
        column("demoColumn"_id).children(
            widget<HeaderWidget>(),
            row("demoBody"_id).children(
                widget<SidebarWidget>(),
                card("demoContentCard"_id).child(widget<PageHost>())
            ),
            widget<StatusWidget>()
        ),
        widget<mk::ToastHost>()
    );
}
~~~

`widget<T>()` 只提供已有控件的类型信息。真实控件仍在父容器里原地构造。第一轮迁移保留默认边距和间距，继续套用项目已有的初始配置，不借语法迁移顺便改外观。

迁移期间可以让应用侧的旧别名和新声明暂时共存。下面是建议纳入编译验收的类型条件，尚未执行。

~~~cpp
using ExpectedCard   = mk::Card<"demoContentCard", PageHost>;
using ExpectedBody   = mk::HBox<"demoBody", SidebarWidget, ExpectedCard>;
using ExpectedColumn = mk::VBox<"demoColumn", HeaderWidget,
                                ExpectedBody, StatusWidget>;
using ExpectedRoot   = mk::Overlay<"demoRoot", ShellTick,
                                   ExpectedColumn, mk::ToastHost>;

using DemoRoot = decltype(demoLayout())::Widget;
static_assert(std::same_as<DemoRoot, ExpectedRoot>);
~~~

这个断言覆盖类型、ID、子项顺序以及容器层级。间距、外观和生命周期仍需要分别检查。

##### 2.2 将布局路径留在视图中

~~~cpp
struct DemoView {
    using Root = decltype(demoLayout())::Widget;
    Root root{};

    DemoView() {
        demoLayout().apply(root);
    }

    DemoView(const DemoView&) = delete;
    DemoView& operator=(const DemoView&) = delete;
    DemoView(DemoView&&) = delete;
    DemoView& operator=(DemoView&&) = delete;
    ~DemoView() = default;

    auto& columnBox() {
        return root.at<"demoColumn">();
    }

    auto& body() {
        return columnBox().at<"demoBody">();
    }

    auto& pages() {
        return body().at<"demoContentCard">().child;
    }

    void setGaps(float vertical, float horizontal) {
        columnBox().spacing = vertical;
        body().spacing = horizontal;
    }
};
~~~

这些访问器适合在视图实现内部配置子项。对外优先提供应用动作，例如“选择页面”“刷新状态文字”“注册导航请求”。具体动作由业务控件已有接口决定。这样就可以把 `pages()` 等访问器设为私有，控制器不需要认识 `Card`。

##### 2.3 Tick 与布局测量

原始代码对 Tick 有两个要求。它不能增加 `VBox` 中的行间距，并且必须在依赖间距的测量之前更新数值。

- **保持现有调度**　将 `ShellTick` 放在 `Overlay` 的第一项，与 `Column` 同级。`VBox` 仍只有页头、主体、状态栏三个直接子项。`ToastHost` 保留在最后，按原绘制顺序覆盖内容。
- **核实测量顺序**　[Overlay::hint 和 draw](../../imgui_mk/modules/layout.cppm#L762) 是两个独立阶段。在父级先请求自然尺寸时，排在首位的 `TickWidget::draw` 不能保证早于整树的 `hint`。应按业务中实际的 Tick 实现判断。仅凭子项顺序无法作出这个保证。
- **依赖窗口级状态时**　若间距仅依赖窗口、字号或已经更新的模型，可以在 `window.onFrame` 内调用 `view.setGaps(...)`，随后移除原 Tick。现有 [回调分发](../../imgui_mk/src/window_impl.cpp#L737) 在窗口布局绘制之前，也在本帧快捷键和文件监视回调之前。这样做会改变根类型和部分调度语义，应单独迁移。不要同时保留两个更新来源。
- **依赖父级实际分配的矩形时**　`onFrame` 不直接提供该矩形。若测量和绘制均取决于分配宽度，宜在持有测量输入的组件内复用同一个纯函数计算间距，确保两处使用同一规则。不要在 `hint` 里修改模型或触发有副作用的业务命令。

`onFrame` 在窗口中保存回调并参与空闲调度。用它更新布局时只注册一次，捕获的视图须覆盖窗口的回调期。固定间距直接写 `.spacing(...)` 即可。

##### 2.4 卡片中的页面怎么初始化

[引擎](../../imgui_mk/modules/engine.cppm) 会从屏幕的 `root` 进入每个静态容器，依次访问 `children` 元组和 [Card](../../imgui_mk/modules/controls_container.cppm) 的 `child`。若组件定义了 `visitChildren(visitor)`，引擎只访问该函数交给 `visitor` 的子项。每个子项只应交给它一次。

例如 `VBox → Card → Page` 中，初始化从外到内，全部完成后 `ready` 从内到外。关闭时 `cleanup` 也从内到外。页面需要窗口服务时实现 `init(Mk::UiContext& ctx)`，只需要自身数据时可用 `init()`。无需在卡片中手工调用子项钩子。普通页面通过 `root` 公开内容。`PageBook` 按静态目录自动装配分组和绘制回调，见 [Gallery 清单](../../apps/gallery/modules/gallery_pages.cppm)。

#### 3. Builder 的接口与类型约定

##### 3.1 应用能使用什么

| 写法 | 最终类型 | 负责的配置 |
|---|---|---|
| `column("id"_id).children(...)` | `VBox<Id, C...>` | `margin`、`spacing` |
| `row("id"_id).children(...)` | `HBox<Id, C...>` | `margin`、`spacing` |
| `overlay("id"_id).children(...)` | `Overlay<Id, C...>` | `margin`，子项顺序沿用声明顺序 |
| `card("id"_id).child(node)` | `Card<Id, C>` | `margin`、`padding`，单子项 |
| `label("id"_id, text)` | `Label<Id>` | 初始化 `text` |
| `button("id"_id, text)` | `Button<Id>` | 初始化 `label`，事件留到装配阶段 |
| `widget<T>()` | `T` | 复用现有静态控件或已经定义好的子树 |

- `"id"_id` 生成一个以 `FixedString` 为模板参数的 `IdTag`。`IdTag` 与 MKUI 的键盘枚举 `Key` 区别明确。实际控件仍使用框架的 `FixedString`。
- `spacing`、`margin`、`padding` 在示例里按值返回新 Builder，重复设置时采用最后一次的值。将中间结果存为变量后，应接住返回值或接着链式调用。`.children(...)` 或 `.child(...)` 结束本节点配置。
- 行列间距、双轴对称边距和卡片内边距沿用现有字段语义。默认值 `-1.f` 使用当前主题，`0.f` 表示显式清零。窗口留白与容器留白会叠加。第一版可在装配后用 `mk::setStretch` 和 `mk::setFixedSize` 处理拉伸、固定尺寸。
- 叶子需要能在实际父控件中默认构造。`widget<T>()` 不接收一个现成对象，适用于已有的静态控件类型。已有不可默认构造的组件可保留原入口，后续按实际构造需求单独设计适配。
- 运行时增删继续使用 `RuntimeList` 等动态容器。`widget<T>()` 可以把动态容器作为静态树上的一个节点，运行时项目仍由该容器管理。

##### 3.2 底层如何保留类型

每个完成配置的节点描述有两个成员约定。`S::Widget` 提供真实类型，`std::move(spec).apply(target)` 将当前节点配置写入已经构造完成的控件。描述内部只保存文案、布局参数和子描述。

~~~cpp
using W = Box<Id, typename S::Widget...>;
~~~

这里的 `Box` 是 `mk::VBox`、`mk::HBox` 或 `mk::Overlay`。`S...` 是所有子描述的类型。容器自身的 `std::tuple<Children...>` 继续持有真实控件。`Card` 通过单个 `child` 递归。相同类型的多个子项由元组下标配对，避免按类型寻找时产生歧义。

~~~text
编译期     decltype(counterLayout())::Widget  →  完整根类型
构造期     Root root{}                         →  真实控件就位
装配期     counterLayout().apply(root)        →  写入文案、间距等初值
挂载期     engine.create<CounterView>(...)   →  运行生命周期、登记中央控件
连接期     bindCounter(view, model)           →  连接事件和只读数据源
运行期     window.run()                       →  复用原生测量、布局和绘制
~~~

`decltype` 不调用布局函数。引擎挂载屏幕时只建立一次描述。`apply` 采用右值限定，允许移动文案，已命名的描述需要写 `std::move(spec).apply(root)`。右值限定本身不能阻止再次移动同一对象，应用应把描述当成一次性配置。不要每帧重建根节点或重新应用初值。

**开销边界**　静态类型和访问路径在编译期决定。`std::string` 文案、描述组装和回调注册有初始化成本，`std::function` 也可能分配内存。装配完成后临时描述销毁，没有额外的每帧 Builder 遍历。模板实例化时间和二进制体积需要实测。

<a id="builder-resources"></a>

##### 3.3 将资源类型传给框架原生控件

[原生控件资源模板](#widget-resources)已接入以下工厂。无资源的计数器示例保留原样。需要资源时，把类型传给工厂，ID 仍由 `"..."_id` 推导。Builder 只转发类型，资源指针保存在最终控件实例上。

~~~cpp
// TrainingState 和 TrainingActions 见引擎方案第 3.2 节。
auto trainingLayout() {
    using namespace ui;
    return column<TrainingState>("training"_id).children(
        label("title"_id, "训练任务"),
        label<const TrainingState>("status"_id, ""),
        widget<mk::ProgressBar<"progress", const TrainingState>>(),
        button<TrainingActions>("cancel"_id, "取消训练")
    );
}
~~~

| 工厂声明 | 最终的原生控件类型 |
|---|---|
| `label<R>(id, text)` | `mk::Label<Id, R>` |
| `button<R>(id, text)` | `mk::Button<Id, std::function<void()>, R>`，保留原生模板的回调参数位置 |
| `card<R>(id).child(node)` | `mk::Card<Id, Child, R>` |
| `column<R>(id).children(...)` | `mk::BasicVBox<Id, R, Children...>`，`row` 与 `overlay` 分别转发到对应的原生容器 |
| `widget<W>()` | `W` 本身，已有控件类型直接保留其资源参数 |

工厂将 `class R = void` 放在可推导的 `Id` 前面。省略 `R` 时，`column(id)` 得到原来的 `mk::VBox<Id, Children...>`。以标签工厂为例，框架使用以下定义。

~~~cpp
template<class R = void, mk::FixedString Id>
auto label(IdTag<Id>, std::string text) {
    using W = mk::Label<Id, R>;
    return CaptionSpec<W, &W::text>{std::move(text)};
}
~~~

容器描述保留 `R`，在 `.children(...)` 或 `.child(...)` 确定子项类型后生成最终控件类型。`apply(root)` 只写布局与文案。视图在 `init()` 或 `init(ctx)` 中给实际控件赋值，例如 `root.at<"status">().resource = &state;`。同一份布局可以用于多扇窗口，每扇窗口提供自己的状态实例。完整绑定与换绑规则见[训练窗口示例](#widget-resources)。

#### 4. 业务边界与生命周期

| 单元 | 拥有的数据 | 允许了解的依赖 |
|---|---|---|
| Model | 业务状态、校验和命令 | 业务类型和标准库 |
| Layout | 控件 ID、静态文案和布局初值 | Builder、控件类型及可选的资源类型声明 |
| View | `root`、路径、资源绑定、格式化和刷新 | 具体控件、MKUI 与本界面的资源接口 |
| Controller | 业务动作与视图事件的映射 | View 的动作接口、Model 的命令和查询 |
| 应用入口 | 实例及其销毁顺序 | 创建窗口、挂载、连接和运行 |

##### 4.1 事件与值

~~~text
点击“增加” → Button → View.onAdd 注册的动作 → Model.add()
下一次测量或绘制 → Label.textFn → Model.value() → View 格式化 → 显示
~~~

- 按钮用现有 [Button::setOnClick](../../imgui_mk/modules/controls_atoms.cppm#L64)。默认按钮只有一个处理函数，重复设置会替换它。同一动作在多个地方需要响应时，先由控制器协调，跨组件广播再考虑 `Mk::EventBus`。
- 数值采用 [Label::textFn](../../imgui_mk/modules/controls_atoms.cppm#L15) 拉取。一次布局中 `hint` 与 `draw` 都可能调用它，读取函数应轻量、无副作用。复杂或异步结果先准备好快照，绘制阶段只读。
- 值标签位于按钮前面，点击后由视图调用 `mk::requestFrame()`，让下一帧读取更新后的数据。主动请求的刷新不等于重建布局描述。
- 输入框若需要校验或撤销，可在 View 里维护编辑缓冲，提交时交给 Controller 调用 Model 校验。避免在每次绘制时无条件覆盖正在编辑的内容。

##### 4.2 挂载和引用安全

[引擎的挂载顺序](../../imgui_mk/modules/engine.cppm)如下。

```text
构造屏幕 → layout().apply(root) → 登记父节点 → 屏幕 init → 控件树 init
        → 控件树 ready → 屏幕 ready → 挂载 root → 返回 WindowHandle
```

示例在 `create` 返回后、`run` 之前连接外部模型。若控件在初始化时就需要资源，由屏幕先持有资源并在 `init` 中显式绑定。引擎保证挂载期间屏幕地址稳定。关闭后用句柄重新查找会得到空指针，后台只保存消息端点。

[EventBus](../../imgui_mk/modules/events.cppm) 随窗口实例生存。把返回的 `EventSubscription` 存为屏幕或组件成员，成员析构会自动退订。窗口通道释放后，仍由外部持有的订阅也会失效。

#### 5. 与现有接口共存

##### 5.1 第一版用已有路径，集中封装

`root.at<"buttons", "add">()` 的每一步都在当前直接子项中匹配 ID。[childIndexById](../../imgui_mk/modules/layout.cppm#L246) 在实例化查询时检查该层匹配数。不同分支可以含有相同 ID。单纯声明一棵树不会自动触发所有路径的重复 ID 检查。

在视图内部集中定义 `onAdd`、`bindValue`、`pages` 等访问点，绝大多数布局变化只需修改这些访问点。这样无需先给全部容器增加成员函数。

##### 5.2 可选扩展及触发条件

| 扩展 | 何时值得引入 | 建议约束 |
|---|---|---|
| `ui::get<"id">(root)` | 多个视图出现大量重复的深层路径 | 只在显式支持的静态子树里计数，零匹配和多匹配都在编译期报错。保留 `at<>` 消歧 |
| `connect` 和 `bindText` | 多种控件反复出现相同的成员函数适配代码 | 从自由函数开始，写入现有回调槽。对成员函数签名和对象寿命给出明确约束，文本格式由 View 决定 |
| 匿名行列 | 大量只参与排列、从不按 ID 访问的容器 | 对匿名节点跳过按 ID 匹配，明确深层访问和对象地址稳定性。初次迁移保留所有原 ID |
| `.stretch(...)`、分轴留白 | 手写几何初值反复出现 | 使用既有布局属性和 `setStretch`，不引入第二套求解器 |

如果实现 `get`，建议先计算各子树匹配数量，唯一命中后用 `if constexpr` 选择对应的下标或 `.child` 并返回引用。保留 const 性质。自定义复合组件默认封装内部树，`RuntimeList` 的运行时项也不参与静态搜索。该接口是备选能力，本文示例无需它。

#### 6. 落地与验收

##### 6.1 分阶段实施建议

| 阶段 | 对应位置 | 交付与退出条件 |
|---|---|---|
| A. 应用侧试用 | 消费方单文件示例 | 计数器独立工作，移动按钮只改变视图，控制器与模型保持原样 |
| A.1 原生控件资源参数 | [原生控件与布局模板](#widget-resources) | 先用原生类型完成训练窗口的只读状态和按钮操作绑定，旧计数器不需要资源参数 |
| B. 框架增量接入 | [builder.cppm](../../imgui_mk/modules/builder.cppm) | 把示例的通用部分移入 `Mk::wg2::builder`，沿用 `:types`、`:layout`、`:controls`，应用侧可使用局部别名 |
| C. 暴露模块 | [mkui.cppm](../../imgui_mk/modules/mkui.cppm)、[imgui_mk/CMakeLists.txt](../../imgui_mk/CMakeLists.txt) | 在主接口 `export import :builder;`，在 `MKUI_MODULE_FILES` 添加模块文件。消费方仍只需 `import mkui;` |
| D. 迁移示例应用 | 业务端的界面声明和视图适配代码 | 保留旧 ID、Tick 顺序、Toast 层和业务绑定，验证卡片中的页面生命周期 |
| E. 评估后续简化 | 只针对迁移中反复出现的问题 | 独立考虑匿名容器、编译期查找或 Tick 调度，便于定位行为差异 |

若业务端按模块拆分，`counter.model` 只导入标准库，`counter.view` 包含布局和视图适配，`counter.controller` 导入前两者。`main.cpp` 组合三者并持有窗口句柄。示例工厂和模板对外发布时使用模块导出声明，通用 Builder 不依赖任何计数器或示例应用类型。

##### 6.2 增量验收范围

| 用例 | 检查内容 | 预期 |
|---|---|---|
| 静态类型 | 对比旧示例应用根类型与新 `Spec::Widget` | `std::same_as` 成立，原 `at<>` 访问保持引用类型 |
| 编译期约束 | 对 `overlay(...)` 调用 `spacing`、给 `card(...).child(...)` 两个参数、查询缺失或同层重复 ID | 对应非法表达式被拒绝，正常目标不混入故意失败的代码 |
| 结构与属性 | 默认值、显式零、重复设置、两个同类型子项 | 主题默认值保留，最后一次配置生效，子项按位置对应 |
| 模型 | 初始、增加、减少、重置，独立于窗口 | 普通输入 `0 → 1 → 0 → -1 → 0` 与命令顺序一致 |
| 事件与展示 | 一个按钮一次点击，多次读取显示文本 | 命令只执行一次，重复读取不改变模型，下一帧显示更新 |
| 实例隔离 | 创建两个计数器，操作其中一个 | 另一实例的数值、按钮和回调不变 |
| 资源模板转发 | 对比 `decltype(trainingLayout())::Widget` 和引擎方案的 `TrainingScreen::Root` | 两者类型一致，`status.resource` 保留只读限定，普通标题不增加资源指针 |
| 初始布局与缩放 | 切换字号或窗口尺寸，观察间距和叠放 | Tick 不占行，间距在所需测量前生效，Toast 保持最上层 |
| 生命周期 | 带计数器的自定义页面置于 Card 中 | 每次预期挂载恰好一次 init、一次 ready，窗口关闭后没有悬空调用 |
| 兼容性 | 原有静态子树通过 `widget<T>()` 加入 Builder | 仍可通过旧路径访问，稳态绘制不再调用布局声明函数 |

[定向用例](../../test/wg2_builder_test.cpp)覆盖类型、属性、换绑、生命周期及窗口代次。`mkui_chain_counter --smoke` 检查两套独立模型和重复读取。示例应用的实际组件与业务绑定由消费项目提供，表中的迁移步骤和跨屏操作仍需在对应应用中验收。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-counter"></a>

### 5.4 计数器

<details><summary>展开历史记录 · 工厂模板展开和早期单文件示例</summary>

> **历史资料**　原文件 `docs/wg2/chain-builder-example.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

[返回设计方案](#source-builder)

这是一份完整的 C++23 单文件参考代码。适用于已经可以 `import std; import mkui;` 的应用目标。代码块包含 Builder、计数器、事件连接和窗口入口，示例辅助类型都在本文件中定义。它沿用仓库的 [首个窗口示例](../../tutorials/modules/lesson00.cppm)，在主程序侧增加声明式写法。

**阅读顺序**　先看 `counterLayout()` 和 `bindCounter()`，再看 `BoxBuilder::children()`。前两者分别回答“界面长什么样”和“点击后做什么”。第三个函数把声明映射回 MKUI 的真实容器类型。

**工程版本**　[mkui_chain_counter](../../examples/chain_counter/main.cpp) 直接使用 SDK 导出的 `Mk::wg2::builder`，可加 `--smoke` 检查命令顺序、重复读取与实例隔离。下方保留展开的工厂定义，方便逐段阅读。复制到已有工程时可将整个 `namespace ui { … }` 替换为 `namespace ui = Mk::wg2::builder;`。

本例演示省略资源模板参数的写法，沿用现有 SDK。需要让原生控件直接持有类型化资源指针时，参见[训练窗口声明与绑定](#widget-resources)和[对应的 Builder 写法](#builder-resources)。

#### main.cpp

~~~cpp
import std;
import mkui;

namespace {
namespace mk = Mk::wg2;

namespace ui {

// 1. 让字符串字面量参与类型推导。
template<mk::FixedString Id>
struct IdTag {};

template<mk::FixedString Id>
consteval auto operator""_id() {
    return IdTag<Id>{};
}

// 2. 每个描述都给出最终控件类型，并能把配置写入已就位的控件。
template<class S>
concept Spec = requires(S&& spec, typename S::Widget& target) {
    { std::move(spec).apply(target) } -> std::same_as<void>;
};

// 已有组件可以直接加入树，沿用组件自身的默认配置。
template<class W>
struct WidgetSpec {
    using Widget = W;
    void apply(W&) && {}
};

template<class W>
constexpr auto widget() {
    return WidgetSpec<W>{};
}

// 3. 文案由描述持有，装配时移交给实际控件。
template<class W, std::string W::* Field>
struct CaptionSpec {
    using Widget = W;
    std::string text;

    void apply(W& target) && {
        target.*Field = std::move(text);
    }
};

template<mk::FixedString Id>
auto label(IdTag<Id>, std::string text) {
    using W = mk::Label<Id>;
    return CaptionSpec<W, &W::text>{std::move(text)};
}

template<mk::FixedString Id>
auto button(IdTag<Id>, std::string text) {
    using W = mk::Button<Id>;
    return CaptionSpec<W, &W::label>{std::move(text)};
}

// 4. 用同一组下标将子描述和真实子控件配对。
template<class W, Spec... S>
struct BoxSpec {
    using Widget = W;
    float gap;
    float inset;
    std::tuple<S...> nodes;

    void apply(W& target) && {
        target.marginX = target.marginY = inset;
        if constexpr (requires { target.spacing; }) {
            target.spacing = gap;
        }

        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (std::move(std::get<I>(nodes)).apply(
                std::get<I>(target.children)), ...);
        }(std::index_sequence_for<S...>{});
    }
};

template<template<mk::FixedString, class...> class Box, mk::FixedString Id>
struct BoxBuilder {
    float gap = -1.0f;
    float inset = -1.0f;

    [[nodiscard]] constexpr BoxBuilder margin(float value) const {
        return {gap, value};
    }

    // VBox 和 HBox 支持 spacing，Overlay 没有此属性。
    [[nodiscard]] constexpr BoxBuilder spacing(float value) const
        requires requires(Box<Id>& box) { box.spacing; }
    {
        return {value, inset};
    }

    template<Spec... S>
    [[nodiscard]] auto children(S... specs) const {
        using W = Box<Id, typename S::Widget...>;
        return BoxSpec<W, S...>{
            gap, inset, std::tuple<S...>{std::move(specs)...}
        };
    }
};

template<mk::FixedString Id>
constexpr auto column(IdTag<Id>) {
    return BoxBuilder<mk::VBox, Id>{};
}

template<mk::FixedString Id>
constexpr auto row(IdTag<Id>) {
    return BoxBuilder<mk::HBox, Id>{};
}

template<mk::FixedString Id>
constexpr auto overlay(IdTag<Id>) {
    return BoxBuilder<mk::Overlay, Id>{};
}

// 5. Card 只有一个 child，类型签名直接约束子项数。
template<class W, Spec S>
struct CardSpec {
    using Widget = W;
    float inset;
    float pad;
    S content;

    void apply(W& target) && {
        target.marginX = target.marginY = inset;
        target.paddingX = target.paddingY = pad;
        std::move(content).apply(target.child);
    }
};

template<mk::FixedString Id>
struct CardBuilder {
    float inset = -1.0f;
    float pad = -1.0f;

    [[nodiscard]] constexpr CardBuilder margin(float value) const {
        return {value, pad};
    }

    [[nodiscard]] constexpr CardBuilder padding(float value) const {
        return {inset, value};
    }

    template<Spec S>
    [[nodiscard]] auto child(S content) const {
        using W = mk::Card<Id, typename S::Widget>;
        return CardSpec<W, S>{inset, pad, std::move(content)};
    }
};

template<mk::FixedString Id>
constexpr auto card(IdTag<Id>) {
    return CardBuilder<Id>{};
}

} // namespace ui

// 6. 视图声明。这里只出现控件、ID、文案和布局。
auto counterLayout() {
    using namespace ui;

    return column("root"_id)
        .margin(20)
        .spacing(12)
        .children(
            label("title"_id, "计数器"),
            label("value"_id, ""),
            row("buttons"_id)
                .margin(0)
                .spacing(8)
                .children(
                    button("add"_id,   "增加"),
                    button("sub"_id,   "减少"),
                    button("reset"_id, "重置")
                )
        );
}

// 7. 视图负责控件路径、格式化和刷新，不依赖 CounterModel。
struct CounterView {
    using Root = decltype(counterLayout())::Widget;
    Root root{};

    CounterView() = default;
    auto layout() { return counterLayout(); }

    CounterView(const CounterView&) = delete;
    CounterView& operator=(const CounterView&) = delete;
    CounterView(CounterView&&) = delete;
    CounterView& operator=(CounterView&&) = delete;
    ~CounterView() = default;

    void onAdd(auto action) {
        listen(root.at<"buttons", "add">(), std::move(action));
    }

    void onSub(auto action) {
        listen(root.at<"buttons", "sub">(), std::move(action));
    }

    void onReset(auto action) {
        listen(root.at<"buttons", "reset">(), std::move(action));
    }

    void bindValue(auto read) {
        root.at<"value">().textFn = [read = std::move(read)] {
            return std::to_string(read());
        };
    }

private:
    static void listen(auto& button, auto action) {
        button.setOnClick([action = std::move(action)] {
            action();
            mk::requestFrame();
        });
    }
};

// 8. 模型可以单独放入一个只依赖标准库的文件。
class CounterModel {
public:
    void add() {
        if (count_ < std::numeric_limits<std::int64_t>::max()) ++count_;
    }

    void sub() {
        if (count_ > std::numeric_limits<std::int64_t>::min()) --count_;
    }

    void reset() { count_ = 0; }
    [[nodiscard]] std::int64_t value() const { return count_; }

private:
    std::int64_t count_ = 0;
};

// 9. 控制器只有连接工作，用一个函数即可，不持有控件路径。
void bindCounter(CounterView& view, CounterModel& model) {
    view.onAdd([&model] { model.add(); });
    view.onSub([&model] { model.sub(); });
    view.onReset([&model] { model.reset(); });
    view.bindValue([&model] { return model.value(); });
}

} // namespace

// 10. 模型的生命周期覆盖窗口回调。
int main() {
    CounterModel model;
    auto& engine = Mk::engine();
    auto screen = engine.create<CounterView>("MKUI 计数器", {}, 600, 400);
    bindCounter(*screen.get(), model);
    return engine.run();
}
~~~

#### 哪些地方可以直接替换

| 想实现的变化 | 只需要关注的地方 |
|---|---|
| 把三个按钮竖排 | `counterLayout()` 的 `row("buttons"_id)` 换成 `column("buttons"_id)`，ID 与路径保持不变 |
| 改为每次增加 5 | `CounterModel::add()`，同时将上界判断改为 `count_ <= std::numeric_limits<std::int64_t>::max() - 5` |
| 显示“当前数值 5” | `CounterView::bindValue()` 的格式化逻辑 |
| 把重置按钮移到根节点 | 移动 `button("reset"_id, …)`，将 `onReset` 改用 `root.at<"reset">()` |
| 将计数值放进卡片 | 用 `card("panel"_id).padding(12).child(label("value"_id, ""))`，将 `bindValue` 改用 `root.at<"panel">().child.textFn` |
| 在现有工程中只试行计数器 | 可省去 `widget`、`overlay` 和 `Card` 相关代码。它们用来支持主方案里的示例应用界面 |

#### 生命周期与适用范围

- `decltype(counterLayout())` 不执行函数。引擎挂载 `CounterView` 时通过 `layout()` 调用一次 `counterLayout()`。`apply` 调用完成后，临时描述随完整表达式结束释放。`root` 持有真实控件和文案。
- `button` 采用 MKUI 默认的 `Button<Id>`，回调目标需要满足其 `std::function<void()>` 的可复制要求。示例绑定的是引用捕获的可复制闭包。`setOnClick` 再次赋值会替换先前的单个处理函数。
- 引擎持有窗口和视图。模型存活时间覆盖视图回调，视图地址在窗口挂载期间保持不变。涉及后端资源的组件应把这部分初始化放入 `init(ctx)`，并按其资源约定安排清理。
- 值标签排在按钮之前。点击改变模型时，标签在这一帧可能已经绘制完毕，所以点击后请求下一帧。`textFn` 只读数据，测量和绘制都可以安全调用。
- 例子面向 UI 线程上的计数交互。模型允许负数，达到 `std::int64_t` 极值后忽略继续越界的操作。这里的计数规则只用于示例，调整上下界不需要改按钮或事件连接。
- 示例使用 MKUI 现有路径访问和回调接口。`get`、`connect`、自动双向绑定、全局事件总线都不参与这个示例。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-layout"></a>

### 5.5 窗口布局

<details><summary>展开历史记录 · 原始 A01–A11 验收项和实施记录</summary>

> **历史资料**　原文件 `docs/wg2/window-layout-requirements.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

**状态**　已实现（2026-12-12；实现落点与验收覆盖见文末 §9）
**日期**　2026-12-12
**适用范围**　`Mk::window`、`Mk::wg2` 布局与控件，以及工作台接入

#### 1. 目标与现状

**窗口应当直接管理多个同级控件。一棵完整的控件树可以作为一个复合控件参与窗口布局。** 窗口测量并排列自己的直接子项，复合控件接收窗口分配的矩形，再排列自己的子项。应用可以独立挂载工具栏、编辑区和状态栏，也可以继续把已有界面整体挂载。

| 使用场景 | 用户应能完成的操作 |
|---|---|
| 窗口中只有一张表、一个图或一个自定义控件 | 一行挂载，获得整个可用内容区 |
| 多个普通控件 | 直接添加到窗口，选择横排、纵排或叠放 |
| 编辑区本身是一棵控件树 | 将编辑区作为一个子项参与伸缩，原位切换编辑区，保留兄弟控件的状态 |
| 需要内边距、固定尺寸或对齐 | 分别设置窗口四边内边距、控件尺寸和该项的对齐方式 |
| 需要自由定位 | 按坐标或边缘锚点摆放真实控件，保留点击、键盘输入和焦点；自绘图形继续使用 `Canvas` |

当前窗口保存一个中央挂载回调。帧内扣除对称边距后，框架把剩余矩形直接传给根控件。同一对象再次挂载会按地址提前返回，因此修改边距可能无效。根布局入口也没有统一求解根控件的尺寸覆盖。现有 `Button::draw` 调用后端按钮时只传标签，父布局算出的固定尺寸未必反映到按钮外观和命中区域。[窗口实现](../../imgui_mk/src/window_impl.cpp) · [控件绘制入口](../../imgui_mk/modules/widget.cppm) · [按钮实现](../../imgui_mk/modules/controls_atoms.cppm)

#### 2. 布局模型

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

#### 3. SDK 接口与挂载规则

在屏幕的 `init(ctx)` 中通过 `ctx.window` 配置布局，引擎完成初始化后将 `root` 设为中央项。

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
| `Mk::engine().create<Screen>(...)` | 创建并持有屏幕，先运行 `init` 和 `ready`，再将 `root` 设为中央项。普通 `addWidget` 只负责布局。 |

**默认布局。** 默认使用纵向布局。只有一个可见子项时，整个内容区作为它的可用矩形，再应用显式尺寸与对齐；普通按钮保留自然绘制尺寸，表格等可填充控件可利用整个矩形。无参数的 `setCentralWidget(widget)` 使用窗口当前的内边距。需要在换页时重置边距的调用方显式使用 `setPadding({})`。

**重复挂载与所有权。** 挂载接口只借用地址稳定的左值。同一对象在同一窗口最多出现一次。将已挂载的普通子项设为中央项时，已有中央项则占用原中央项的位置并撤掉重复登记，尚无中央项则原地标记。跨窗口移动须先解除原挂载，再加入目标窗口。控件持有者负责在挂载期间保持对象有效。

#### 4. 尺寸、对齐和自由定位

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

#### 5. 调用示例

以下示例描述目标 SDK 的应用侧写法。工作台中 `editor` 可以拥有一整棵控件树；图表窗口中的 `reset` 是普通按钮。

~~~cpp
export module workbench.window_layout;
import std;
import mkui;

namespace ui = Mk::wg2;

export void mountWorkbench(Mk::window& win,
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

export void mountChart(Mk::window& win,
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

#### 6. 帧时序、输入与 SDK 约束

- **生效时机。** 布局开始前执行的帧回调、快捷键和监听器可以影响本帧布局。测量或绘制期间发生的新增、替换和布局策略切换，在下一次布局开始前按调用顺序提交。移除尚未绘制的项时本帧跳过它。布局或挂载发生变化应唤醒窗口，使按需渲染模式下的更新可见。
- **对象生命周期。** 控件可以在自己的点击回调中请求移除。持有者须等当前测量或绘制调用返回后才销毁对象。已移除的对象在后续提交和下一帧都不得再被解引用。
- **输入与状态。** 挂载标识独立于数组下标。替换中央项、移除前面的兄弟项或切换布局策略后，仍可见且仍挂载的输入框应保留编辑内容和焦点。点击浮在图表上的复位按钮只触发一次按钮操作，只有图表接收到起始按下时才开始拖动。
- **模块边界。** 公开接口、内部接口、实现、测试和工具均采用 C++23 命名模块，并显式使用 `import std;`。对应用提供 MKUI 自有布局类型。Dear ImGui 头文件留在需要它们的实现单元，SDK 调用方通过 `import mkui;` 使用布局能力。
- **工作台兼容。** 几何缓存启用时，移动静态标签应保持字形、颜色和裁剪正确。工作台继续通过 SDK 的字体回退接口加载日韩字体，布局改造应允许使用已安装的 SDK 独立构建工作台。

#### 7. 验收条件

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
| A11 屏幕装配 | 在屏幕中挂载中央项和独立状态栏 | 中央项与状态栏都参与窗口布局 |

#### 8. 交付顺序与代码落点

| 阶段 | 交付内容 | 主要验收项 |
|---|---|---|
| 1. 直接子项管理 | 窗口级挂载记录、稳定身份、中央项原位替换、边距更新、回调中增删和旧装配入口 | A01、A03、A08、A11 |
| 2. 行列与尺寸 | 窗口与现有容器共享行列求解，支持对齐、伸缩、显式尺寸和按钮命中 | A02、A04、A05 |
| 3. 叠放与自由定位 | 锚点求解、父区裁剪、上层命中和装饰项穿透 | A06、A07、A09 |
| 4. 工作台迁移 | 将工具栏、编辑区和状态栏分别挂到窗口，沿用编辑区内部控件树，使用安装版 SDK | A10，复核 A02、A03 |

实现可在窗口模块中将借用控件适配为对象地址及共享操作表，直接子项逐项经 `drawWidget` 提交，以复用样式、焦点与几何缓存。行列求解器可接收 `std::span`，静态容器继续使用栈数组，窗口复用自己的缓冲区。窗口内容布局策略沿用本文列出的独立名称；已有 `Mk::WindowLayout` 继续用于原生窗口位置和尺寸持久化。[窗口接口](../../imgui_mk/modules/window.cppm) · [行列求解与叠放容器](../../imgui_mk/modules/layout.cppm) · [wg2 布局教程](../../tutorials/lessons/lesson-07-layout.md)

#### 9. 实施状态（2026-12-12）

##### 代码落点

| 内容 | 位置 |
|---|---|
| 公开值类型（`Insets` / `Align` / `Axis` / `Placement` / 四种布局策略 / `BorrowedWidget`） | `imgui_mk/modules/layout.cppm` |
| 行列求解器改为 `std::span` 输入（静态容器与窗口共用）、单子项/交叉轴规则 | `imgui_mk/modules/layout.cppm` |
| 窗口级布局引擎（登记表、帧快照、Column/Row/Overlay/Anchor、裁剪、绘制、回调期变更） | `imgui_mk/modules/window_layout.cppm` |
| `Mk::window` 的 `setLayout/setPadding/addWidget/setPlacement/removeWidget/setCentralWidget` | `imgui_mk/modules/window.cppm`、`imgui_mk/src/window_impl.cpp` |
| 尺寸权威（显式固定/填充轴影响实际控件尺寸）与按钮点击区域 | `imgui_mk/modules/widget.cppm`、`imgui_mk/modules/controls_atoms.cppm` |
| 指针穿透所需的 `SetNextItemAllowOverlap` 后端入口 | `imgui_mk/modules/backend.cppm`、`imgui_mk/src/backend_core.cpp` |
| 可运行示例（工具栏/编辑区/状态栏 + 锚点叠放） | `examples/window_layout/main.cpp`（目标 `mkui_window_layout_demo`） |

##### 验收覆盖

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
| A11 | `Wg2Layout.WindowCentralPlusIndependentStatusBar` 和 `Wg2Window.CentralWidgetTakesStaticTreeOnly` |

测试文件：`test/wg2_window_layout_test.cpp`（suite `Wg2Layout`），随 `unit_tests` 运行。

##### 实现约定与限制

- **帧时序**：布局开始时取一次快照；绘制回调中的新增/替换/策略切换立即写入登记表，但本帧快照不变，
  因此 UI 从下一帧起反映变更；移除会立即打墓碑，尚未绘制的项本帧跳过（A08）。
- **身份**：直接子项以控件对象地址为稳定身份，与数组下标无关；中央项替换保留原位置的放置参数。
- **Column/Row**：主轴复用静态容器的测量、伸缩与尺寸覆盖规则；交叉轴按 `Placement` 的交叉轴表达式
  对齐（文档 §4.2 只要求交叉轴对齐，主轴锚点表达式在此两种策略下不使用）。
- **指针穿透**：`Placement::withPointerPassthrough()` 给该子项提交的 item 加 AllowOverlap 标记，
  使上层交互控件优先获得指针操作；装饰项内部若再开原生作用域（BeginChild 等）不保证穿透。
- **按钮尺寸**：控件尺寸覆盖（`setFixedSize/setPrefSize/…`）或窗口/布局显式声明的 Fill/Between 跨度
  才算“显式轴”，此时按钮按布局矩形绘制与命中；自然尺寸按钮即使拿到剩余空间也保持原绘制/点击尺寸。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-post"></a>

### 5.6 跨线程投递

<details><summary>展开历史记录 · 队列、唤醒和任务生命周期</summary>

> **历史资料**　原文件 `docs/window-post-requirements.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

**状态**　需求提案，尚未实现
**日期**　2026-12-13
**适用范围**　`Mk::engine()`、窗口句柄、投递端点和事件后端

#### 1. 用户要解决的问题

后台任务结束时，工作线程需要把一小段操作交给 UI 线程。例如，训练线程已经保存了模型路径和结束状态，此时工作台正在最小化。**即使窗口一直没有恢复、用户没有输入，UI 线程也应当能收取结果，清除“正在训练”状态。** 恢复窗口后的第一帧应显示最新结果，期间无需绘制隐藏的窗口。

应用只需 `import mkui;` 就能使用这一能力。调用方无需获取原生窗口句柄、分配系统消息编号、安装窗口过程或在工作线程操作控件。

| 场景 | 预期行为 |
|---|---|
| 窗口可见，事件循环正空闲等待 | 主循环收到通知，UI 线程执行回调，为目标窗口请求一次刷新 |
| 窗口最小化或隐藏 | 继续执行回调，允许更新业务状态。保持原有可见性，恢复后显示最新状态 |
| 多个窗口并存 | 任务归属于指定窗口。关闭其中一个窗口不会丢弃其他窗口的任务 |
| 后台任务晚于窗口结束 | 旧投递句柄安全失效，晚到的回调无法访问已销毁的窗口 |
| 回调执行期间再次投递 | 新任务留到后续批次，当前调用栈不递归执行新任务 |

首版聚焦单向异步投递。训练、解码、扫描等耗时操作继续由应用管理。同步跨线程调用、任务优先级、定时任务和通用线程池不在本次范围内。

#### 2. 现有行为和限制

| 现有入口 | 代码依据 | 对需求的影响 |
|---|---|---|
| `window.onFrame()` | [window_impl.cpp](../../imgui_mk/src/window_impl.cpp#L643) 的 `State::render()` 在 646 行检查可见性和最小化状态，713 行才执行帧回调 | 最小化时无法依靠帧回调消费结果 |
| `window.requestFrame()` | [window.cppm](../../imgui_mk/modules/window.cppm#L288) 转发到 [State::wake()](../../imgui_mk/src/window_impl.cpp#L450)，更新重绘标志和保活时间 | 没有任务队列，工作线程直接写这些渲染状态还会引入并发访问 |
| `wg2::requestFrame()` | [types.cppm](../../imgui_mk/modules/types.cppm#L509) 中的计数器是 `thread_local` | 后台线程递增自己的计数器无法通知 UI 线程 |
| `EventBus::emit()` | [events.cppm](../../imgui_mk/modules/events.cppm#L70) 直接调用订阅者 | 回调运行在发出事件的线程。需要 UI 线程处理时，可先投递再发出事件 |
| `Mk::engine().run()` | [调度循环](../../imgui_mk/modules/window.cppm) 统一计算空闲和限帧等待 | 任务派发独立于渲染，收到通知即可唤醒 |

**示例场景**　桌面应用可使用 `SetWindowSubclass` 安装处理函数。后台任务完成后，通过 `PostMessageW` 通知 UI 线程读取结果。业务层继续管理结果、日志和取消状态。

#### 3. 建议的公开接口

以下是拟议的 C++23 接口轮廓。名称可在评审时调整，行为见第 4、5 节。窗口级入口由 `Mk::window` 实现。

```cpp
namespace Mk {
    class UiPoster {
    public:
        UiPoster() noexcept = default;

        template<class F>
        [[nodiscard]] bool post(F&& task) const noexcept;
    };
}

// 以下为 Mk::window 的成员
[[nodiscard]] Mk::UiPoster poster() const noexcept;

template<class F>
[[nodiscard]] bool post(F&& task) const noexcept;
```

| 入口 | 线程与所有权 |
|---|---|
| `window.poster()` | 在 UI 线程取得可复制的投递句柄。可按值传给工作线程，句柄不延长窗口、原生资源或应用状态的寿命 |
| `poster.post(task)` | 支持多个工作线程并发投递，也允许 UI 线程调用。调用方持有自己的句柄副本，任务始终排队，禁止就地执行 |
| `window.post(task)` | 窗口对象存活期间的便捷转发，行为等同于先取句柄再投递。后台长期回调使用预先取得的 `UiPoster`，避免跨线程借用窗口对象 |

##### 3.1 返回值与异常

- **返回 `true`** 表示任务已经入队。只要主循环继续运行、目标窗口未进入关闭流程，任务就应在 UI 线程执行一次。若执行前窗口关闭，任务按第 5 节取消。
- **返回 `false`** 表示任务未入队，随后也不会执行。包括默认空句柄、建窗失败、投递端已关闭、空任务和入队资源不足。不得在失败时改为调用方线程执行。
- 支持无参可调用对象和只可移动捕获。接口内部的任务包装、分配和入队失败不能使 `noexcept` 调用者终止。调用表达式进入 `post` 前发生的捕获构造异常仍由调用方负责。返回失败也不能假定右值参数尚未被移动。
- 任务已经入队后，若后端唤醒失败，应保留任务并记录诊断，由下一次事件或有限超时继续派发。此时不能再返回“未入队”让应用重复提交。
- UI 线程在单个任务边界捕获异常，记录可定位的错误，继续处理其他任务。执行失败的任务不自动重试。

##### 3.2 回调允许做什么

允许在回调中更新应用模型、设置下次绘制读取的控件状态、发出 UI 事件或请求关闭。回调运行于帧外，不能假定存在活动绘制帧或已有目标窗口的图形上下文。直接绘制、访问当前画布等操作应放回绘制阶段。

用户回调应尽快返回。高频进度可以保存最新快照后合并通知，避免每个采样点都进入 UI 队列。框架不能擅自合并不同业务回调。

#### 4. 运行流程与数据流

##### 4.1 从工作线程投递到 UI 线程

```mermaid
sequenceDiagram
    participant W as 工作线程
    participant Q as 窗口任务队列
    participant B as 事件后端
    participant U as UI 主循环
    participant A as 应用状态
    W->>W: 保存任务结果
    W->>Q: poster.post(回调)
    alt 窗口失效或入队失败
        Q-->>W: false，应用保留结果
    else 已接收
        Q->>Q: 同步写入队列，标记有待处理任务
        Q->>B: 请求唤醒，可合并重复唤醒
        Q-->>W: true，无需等待 UI 执行
        B-->>U: 事件等待返回
        U->>Q: 检查关闭状态并取出一个批次
        Q-->>U: 释放队列锁，交给 UI 线程
        alt 目标开始关闭
            U->>U: 取消尚未开始的任务
        else 目标存活
            U->>A: 执行回调，读取结果并更新状态
            U->>U: 标记目标窗口需要刷新
            alt 可见且未最小化
                U->>U: 按正常帧率绘制
            else 隐藏或最小化
                U->>U: 跳过绘制，保留刷新请求
            end
        end
    end
```

任务队列携带可调用对象。业务结果可通过值捕获或由应用在回调中从同步保护的结果槽读取。后端唤醒事件只负责唤醒主循环，不携带业务对象地址。

##### 4.2 主循环派发顺序

```mermaid
flowchart TD
    A[进入主循环] --> B{有待派发任务或待关闭窗口？}
    B -->|有| C[非阻塞处理系统事件]
    B -->|无| D[遵循现有事件等待策略]
    C --> E{目标需要关闭？}
    D --> E
    E -->|是| F[停止接收并取消未开始任务]
    F --> G[执行 onClose 并释放资源]
    E -->|否| T{队列中有任务？}
    T -->|无| L{可见且未最小化？}
    T -->|有| H[取有限批次并释放队列锁]
    H --> I[执行一条 UI 回调并标记待刷新]
    I --> J{回调请求关闭？}
    J -->|是| F
    J -->|否| K{还有本批任务？}
    K -->|有| I
    K -->|无| L
    L -->|是| M[按需执行 onFrame 与渲染]
    L -->|否| N[跳过渲染]
    G --> O[继续处理其他窗口]
    M --> O
    N --> O
    O --> P{仍有存活窗口？}
    P -->|否| Q[退出主循环]
    P -->|是| R{还有积压的任务？}
    R -->|有| A
    R -->|无| S[按需等待，可被新任务唤醒]
    S --> A
```

普通窗口没有待派发任务时直接进入可见性与帧调度判断。不得为了检查队列持续制造空帧。

##### 4.3 顺序、唤醒与公平性

1. **先入队，再唤醒。** 同一窗口按成功入队顺序执行。多个生产者同时提交时以队列确定的顺序为准，跨窗口不保证全局顺序。任务提交前写入的数据经队列同步对回调可见。
2. **两处等待都要响应。** 处理空闲等待、帧率限制等待和补眠区间。待处理任务到达时，UI 线程应先处理任务，再决定是否继续等待渲染时机。低帧率设置不能把任务派发锁定在下一帧。
3. **避免丢失唤醒。** 清除唤醒标志与判断队列为空必须协调。投递与入睡同时发生时，只要还有待处理任务，主循环就不能无条件进入长等待。合并唤醒不影响任务数量。
4. **锁外调用。** 持锁只处理队列与生命周期状态。运行回调、释放用户捕获对象、调用关闭钩子时不持队列锁。投递者无需等待 UI 回调完成，回调只应收取已有结果，避免在 UI 线程等待后台业务完成。
5. **有限批次。** 每轮对各窗口设置有限处理量。执行过程中追加的任务留到下一轮，仍有积压时继续安排派发。输入、关闭及其他窗口均有机会推进。禁止通过嵌套事件循环递归消费同一队列。
6. **按需刷新。** 一个批次执行后可合并为一次刷新请求。隐藏期间不恢复窗口、不抢焦点、不额外提交 GPU 帧。投递由主循环在绘制前派发。

#### 5. 生命周期与关闭语义

投递端和窗口实例绑定。即使 `WindowHandle` 被复制或原生句柄被复用，任务也只能由目标实例消费一次。

| 状态或操作 | 新任务 | 已接收但尚未执行的任务 |
|---|---|---|
| 无效窗口、默认句柄 | 返回 `false` | 无 |
| 已成功创建，尚未进入 `run()` | 可入队 | 第一次进入主循环后处理。若先关闭则取消 |
| 正常、隐藏、最小化 | 可入队 | 继续派发，是否渲染单独判断 |
| `onCloseRequest()` 返回 `CloseAction::Hide` | 可入队 | 保留，重新显示时不重复执行 |
| 真正关闭开始，包括主循环确认关闭或父窗口触发子窗口关闭 | 关闭投递端后返回 `false` | 取消队列中和已取出批次内尚未开始的任务 |
| 已销毁或最后一个窗口退出 | 旧句柄始终返回 `false` | 不得流入下一次运行或新建窗口 |

关闭方与投递方须有明确的同步边界。先成功入队的任务可能因关闭被取消，关闭生效后的投递必须失败。真正关闭时应先停止接收，再取消未开始任务，随后执行既有 `onClose`，最后释放原生资源。保留 `onClose` 在原生窗口销毁前保存布局的能力。

任务内部建议使用 `requestClose()`。若当前任务请求关闭，允许它完成，取下一条任务前重新检查关闭标志。关闭与并发唤醒须同步，后端终止后不得再调用其通知接口。

句柄仅保证目标窗口的投递生命周期。应用仍负责所捕获对象的寿命。对于可提前销毁的页面或会话，使用弱引用或版本检查。入队失败的捕获对象可能在提交线程释放，捕获对象的析构不能依赖当前绘制上下文。

#### 6. 工作台接入示例

以下演示拟议接口的使用方式。工作台在 UI 线程取得句柄，完成信号只捕获轻量句柄和有效期覆盖窗口的应用引用。

```cpp
// UI 线程，窗口和 app 都已初始化
auto ui = window.poster();
app.task_runner.set_completion_signal([ui, &app]() noexcept {
    const bool accepted = ui.post([&app] {
        app.poll_task();
    });
    if (!accepted) {
        // 不在训练线程读取结果。运行中的窗口仍可通过原有轮询收取。
        // 关闭期间的结果由应用原有的退出流程处理。
        return;
    }
});
```

**接入约束**

- 在工作台的既有 `onClose` 回调中解除 `set_completion_signal({})`，保留布局保存和其他清理逻辑。解除通知后仍按原有退出路径停止、回收训练线程，确保 `app` 活到所有使用结束。
- 当前 `TaskRunner` 在持有自身互斥锁时发出完成信号。若 `post` 直接执行回调，`poll_task()` 会尝试重新取得同一把锁。投递必须异步，不能等待回调返回，也不能在失败分支直接调用 `poll_task()`。
- 日志、进度、诊断信息和训练产物保留在现有工作流。帧轮询和完成回调可能先后到达，`take_outcome()` 只消费一次。成功、失败和取消均适用。
- 待新接口通过验收后，应用可移除专用于该通知的 `SetWindowSubclass`、自定义消息、`PostMessageW` 和 `RemoveWindowSubclass`。其他原生窗口功能单独保留。本文不要求 MKUI 引入训练业务依赖。

#### 7. 建议实现位置

| 文件 | 职责 |
|---|---|
| [imgui_mk/modules/window.cppm](../../imgui_mk/modules/window.cppm) | 导出投递句柄与窗口入口，主循环在事件处理后、渲染前派发。兼容已有自定义 `WindowT` 和缺少队列接口的测试窗口 |
| [imgui_mk/src/window_impl.cpp](../../imgui_mk/src/window_impl.cpp) | 持有每个窗口的投递状态，统一处理失效、锁外销毁、关闭与 UI 线程刷新 |
| [imgui_mk/modules/backend.cppm](../../imgui_mk/modules/backend.cppm) 和 [imgui_mk/src/engine.cpp](../../imgui_mk/src/engine.cpp) | 增加事件唤醒抽象。GLFW 后端可用 `glfwPostEmptyEvent()`，协调初始化与终止时序。公开接口不暴露 GLFW、ImGui 或 Win32 类型 |
| [test/wg2_comm_engine_test.cpp](../../test/wg2_comm_engine_test.cpp) 和 [test/CMakeLists.txt](../../test/CMakeLists.txt) | 复用可注入事件源的调度测试，增加可单独筛选的派发用例。真实窗口的唤醒与最小化另做集成验证 |

建议投递句柄弱引用独立的队列控制对象，避免工作线程临时持有最后一份窗口实现所有权并触发图形资源析构。保留 `onFrame`、`requestFrame` 和 `EventBus::emit` 的现有语义，现有应用无需改动即可继续使用。

#### 8. 验收用例

以下为拟议验收项，尚未执行。逻辑用例可使用受控事件循环和同步屏障，真实窗口用例应记录线程 ID、处理计数、绘制计数及事件顺序。超时只用于发现卡死，不能以“等待一段时间后碰巧执行”证明唤醒有效。

| 编号 | 场景与操作 | 通过条件 |
|---|---|---|
| 01 | 工作线程投递带有只可移动数据的回调 | 返回成功，数据完整，回调恰好执行一次，执行线程与运行主循环的线程一致 |
| 02 | UI 线程依次投递 A、B，A 内再次投递 C | 投递处不立即执行。顺序为 A、B、C，C 在后续批次执行，无递归 |
| 03 | 多个线程向同一窗口连续提交带序号的任务 | 每个生产者的顺序保留，无重复、无遗漏，所有回调串行执行 |
| 04 | 主循环进入空闲等待后，工作线程投递，期间没有输入 | 观察到主动唤醒以及任务派发，执行不依赖定时超时或鼠标移动 |
| 05 | 设置低帧率，在帧率等待或补眠期间投递 | 在下一个绘制时限到达前即可处理任务，帧率上限仍有效 |
| 06 | 最小化唯一窗口后，分别模拟成功、失败和取消 | 恢复前 UI 线程已收取结果。期间没有因任务产生绘制，恢复后首帧状态正确 |
| 07 | 隐藏窗口或启用关闭按钮仅隐藏，再投递并重新显示 | 隐藏期间任务完成，窗口保持隐藏，恢复后不重复处理 |
| 08 | 关闭窗口 A，同时向 A、B 投递，随后新建窗口 C | A 未开始的任务被取消，B 正常执行，A 的旧句柄失效，C 不接收 A 的任务 |
| 09 | 同批第一条任务请求关闭，另有待执行任务，`onClose` 内再次投递 | 本批剩余任务取消，关闭钩子只执行一次，可保存布局，再投递返回失败 |
| 10 | 分别用默认句柄、无效窗口、空任务、模拟入队失败进行投递 | 返回 `false`，不执行任务，不向 `noexcept` 边界抛出异常 |
| 11 | 回调抛异常，下一条回调正常，另一路持续产生任务 | 记录异常，后续回调、其他窗口输入与关闭仍能推进 |
| 12 | 在检查队列、进入等待、清除唤醒标志的交界处并发投递 | 无丢失唤醒，无空转。模拟唤醒失败时，已接收任务仍能在后续事件或超时中执行 |
| 13 | 持锁投递一个需要取得同一把锁的回调。让帧轮询和回调都尝试取结果 | 投递者可以先返回并释放锁，无死锁，最终结果仅消费一次 |
| 14 | 建窗后在 `run()` 前投递，分别运行或提前关闭。覆盖句柄副本和假窗口 | 正常运行时执行一次，提前关闭时取消。复制句柄不重复消费，现有窗口用例仍可用 |

**完成标准**　公开接口、运行时行为、关闭边界与上述验收项一致。SDK 使用文档应附带最小工作线程示例，说明投递返回值、对象寿命和帧外限制。工作台后续可独立迁移完成通知，验证时无需真实训练模型即可复现该交互。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-controls"></a>

### 5.7 控件层

<details><summary>展开历史记录 · 原始控件清单、组件约束和页面装配</summary>

> **历史资料**　原文件 `docs/wg2/README.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

> **模块化说明（2026-12）**：wg2 已迁为 C++23 命名模块 `mkui` 的分区，公开入口是
> `import std; import mkui;`。本文下文中出现的 `x.h` 文件名对应迁移前的头文件布局，
> 现在对应关系见[模块重构方案](#source-modules)与[迁移手册](#source-cookbook)。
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

### Mk::wg2

按“纯编译期静态树 + 动态按需 opt-in”方案新增的控件层。旧的 `Mk::wg` 保持兼容。

#### 原生 ImGui 适配补齐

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

#### 已完成的第一阶段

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
  - `Mk::engine().create<Screen>()` 挂载屏幕并登记控件父节点。
- `tree.h`
  - `init` 从父到子执行，`ready` 和 `cleanup` 从子到父执行。静态子树通过 `visitChildren`、`children`、`child` 或 `root` 公开。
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
- 屏幕在 `onCloseRequest()` 中决定接受、隐藏或拒绝关闭。真正退出时会执行一次 `cleanup()`，此时可保存窗口布局。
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

#### 使用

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

##### 组合面准入（新节点先过这条）

进树的节点要么**自己产生像素**，要么**改变孩子的画法/量法**（作用域控件：`Group / ClipRect / Indent / ItemWidth / When`）。
只跑代码、屏幕上什么都不变的钩子不是控件：

| 需求 | 归宿 |
|---|---|
| 全局/窗口级每帧逻辑（拉数据、计时） | `ctx.window->onFrame([this]{ ... })`，引擎在 user UI 之前分发 |
| 控件自己的每帧逻辑（动画、跟随鼠标） | 写进该控件的 `hint()` / `draw()`（`Motion` / `Transition` 就是这样） |
| 一段子树的每帧逻辑 | 组件自己的 `update()`，由宿主或 `init(ctx)` 调用 |

> 不要为了拿一个每帧回调而在树里放空节点：它不产生像素却仍占一个布局条目（`VBox` 会为它算一段间距），
> 且 `draw` 期执行意味着本帧几何已经解算完 —— 改尺寸/可见性要晚一帧才生效。


#### 事件驱动渲染与动画

窗口默认**按需出帧**：没有输入、没有动画时不出帧（空闲 CPU ≈ 0，多窗口下也不抢 vblank）。
代价是「时间驱动的动画」不会自动跑起来——必须显式声明续帧：

| 场景 | 做法 |
|---|---|
| 控件自己的动画（旋转 / 淡出） | 在 `draw()` / `hint()` 里调用 `wg2::requestFrame()`（`Spinner` / `ToastHost` 已内置） |
| 页面级动画（波形 / 仪表盘） | 在取数据的回调里调用 `wg2::requestFrame()`；相位用 `metrics::time()`，**不要用 `frameIndex()`** |
| 整窗口都在动 | `window::setContinuousRendering(true)`（退回连续出帧） |
| 异步任务完成 / 定时器到期 | `window::requestFrame()` 唤醒一次 |

`requestFrame()` 只对当前帧有效：每帧都调用才会连续出帧，动画结束不再调用即自动停帧。

#### 自动装配页面

```cpp
import std;
import mkui;

using namespace Mk::wg2;
struct Intro {
    static constexpr auto title = "首页";
    Label<"intro"> root{"欢迎"};
};
struct Settings {
    static constexpr auto title = "设置";
    Label<"settings"> root{"设置内容"};
};
struct Shell {
    using Pages = std::tuple<Intro, PageGroup<"工具", Settings>>;
    PageBook<"book", EmptyFooter, void, Pages> root;
};

int main() {
    auto& engine = Mk::engine();
    auto shell = engine.create<Shell>("演示");
    return engine.run();
}
```

这段代码创建两个页面并自动装配导航。屏幕和页面不必写 `ready()` 或 `cleanup()`。需要读取已装配好的页簿时可给屏幕添加 `ready()`。窗口真正关闭时，框架清空页簿、解除资源借用和事件订阅。外部数据仍由其所有者管理。

#### 验证

- `test/`：gtest 单测按层拆分（见 `test/README.md`）：`wg2_core` / `wg2_components_*` / `wg2_layout_*` / `wg2_loop_*` / `wg2_comm_*`，
  随 `BUILD_TESTING=ON` 编入 `unit_tests`；`ctest -R Wg2` 可按层跑（原 `wg2_smoke`、`wg2_test`、`mkui_test` 已并入该体系）
- [教程](../../tutorials/README.md) 通过 `find_package(mkui)` 使用安装包。
- [Gallery](../../apps/gallery/README.md) 用 [Catalog](../../apps/gallery/modules/gallery_pages.cppm) 组织 30 个演示页。运行 `gallery --smoke` 会遍历页面，检查导航、主题和双窗口关闭行为。
- [主窗口](../../apps/gallery/modules/gallery_screen.cppm) 与 [检查器](../../apps/gallery/modules/gallery_inspector.cppm) 使用 `Mk::engine()` 管理生命周期，通过窗口端点同步主题。
- [应用示例](../../apps/gallery/pages/application.cppm) 展示主题、多窗口和文件选择器。[代码片段](../../apps/gallery/modules/gallery_snippets.cppm) 供演示页展示与复制。
- [mkui:style](../../imgui_mk/modules/style.cppm) 提供 `Theme`、`setDefaultTheme`、`scaledForMonitor`、`loadTextureRGBA` 和 `deleteTexture`。

#### 已删除旧兼容层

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

#### 尚未迁移

- 旧教程配套源码 `tutorial03..12`：教程已整体移出本仓库（`<旧教程目录>`），
  其中仍使用已移除的 `Mk::wg` 兼容层，在那边以 `find_package(mkui)` 独立构建时自动跳过

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-modules"></a>

### 5.8 模块化设计

<details><summary>展开历史记录 · 公开边界、模块拆分与构建批次</summary>

> **历史资料**　原文件 `docs/imgui-header-refactor.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

目标是让应用写 `import std;` 和 `import mkui;`，链接 `Mk::mkui` 即可创建窗口、组合静态控件树和编写自定义控件。框架保留 `Mk`、`Mk::wg2` 命名空间。标准库通过 `import std;` 引入。ImGui 的声明、宏和数据布局归后端所有。本文是设计交付，模块名、目录和新增接口均为拟议设计。

#### 1. 迁移边界

目前框架的 43 个头文件中有 28 个直接包含 `imgui.h`。`Mainwindow.h`、`mkui.h` 和 `wg2.h` 又会把这些依赖传给调用方。当前根 CMake 将 ImGui、GLAD 和框架的头安装到同一目录。迁移需要同时改变代码所属模块、类型所有权和 SDK 安装内容。

| 范围 | 拟定归属 | 对外可见性 |
|---|---|---|
| 公开 API、静态控件、自定义控件协议 | 主模块 `mkui` 与其接口分区 | SDK 只公布导入入口 `mkui` |
| 窗口状态、绘制、缓存、字体、纹理、平台适配 | `module mkui;` 实现单元，必要时增加内部实现分区 | 框架内部 |
| 仓库随附的 Dear ImGui、两个 ImGui 后端、GLAD | 私有命名模块，例如 `mkui_vendor.imgui`、`mkui_vendor.glad` | 框架实现可导入 |
| gallery 和各课教程 | `mkui_gallery`、各自独立的 `mkui_tutorial.lesson00` 等 | 各可执行目标内部 |
| 测试夹具、用例和基准程序 | `mkui_test_support`、`mkui_tests`、`mkui_bench` | 仅开发构建 |
| GLFW、Windows SDK、GoogleTest 等外部依赖 | 由对应实现或测试目标接入 | 它们提供的宏、C ABI 和平台声明留在使用处 |

每个项目模块接口、分区、实现和工具单元都显式写 `import std;`，包括只转发其他分区的主接口。把 `#include <string>`、`<functional>`、`<vector>` 等替换为标准库模块。只有确实依赖宏或原生 SDK 声明的实现、测试单元才使用全局模块片段 `module;`。例如 GoogleTest 的 `TEST` 宏、Win32 的回调约定以及原生可变参数的 `va_start` 需要在预处理阶段可见。业务代码之间通过模块导入取得声明。

#### 2. 模块如何拆

| 接口分区 | 从哪些现有文件迁入 | 公开内容与依赖方向 |
|---|---|---|
| `mkui:types` | `core.h`、`canvas.h` 的基础类型 | `FixedString`、`Id`、`Size`、`Rect`、`Policy`、框架坐标、颜色、键位、资源句柄。只依赖标准库 |
| `mkui:style` | `style.h`、`font.h`、`texture.h` 的公开部分 | `Theme`、`WidgetStyle`、字体及纹理 API。依赖 `:types` |
| `mkui:widget` | `core.h`、`widget.h`、`canvas.h` 的控件协议部分 | `ChromeSlot`、`StaticWidget`、`Canvas`、`drawWidget<W>`、`drawFlow<W>`。依赖基础类型和样式 |
| `mkui:layout` | `static_layout.h`、`dynamic.h`、`tree.h`、`mount.h` | 静态树、运行时容器、两遍布局、`at<>()` 和树遍历，依赖控件协议 |
| `mkui:controls` | `basic_widgets.h`、`widgets/` | 原子与组合控件。按输入、容器、表格等拆物理文件时，可再建接口分区，由此分区重导出 |
| `mkui:events`、`mkui:window` | `events.h`、`window.h`、`mkui.h`、`ui_context.h`、`Mainwindow.h` | 事件总线、窗口、模板引擎、根控件挂载和应用入口。窗口依赖布局协议，事件总线只依赖自己需要的事件值类型 |
| 字符串及辅助功能 | `string_mk/mk_string.h`、`i18n.h`、`motion.h`、`platform.h` | 仍在使用的公开 API 通过相应接口分区重导出。平台操作实体放在实现单元 |

主接口负责组装 SDK。每个分区显式导入自己用到的前置分区。例如 `:layout` 在自己的文件中写 `import :widget;`。外部应用只需导入主模块。C++ 要求接口分区由主接口直接或间接重导出，其他模块不能直接导入这些分区。[C++23 模块单元与分区](https://timsong-cpp.github.io/cppwp/n4950/module.unit)

```cpp
// imgui_mk/modules/mkui.cppm
export module mkui;
import std;

export import :types;
export import :style;
export import :widget;
export import :layout;
export import :controls;
export import :events;
export import :window;
```

#### 3. 模板与 ImGui 的分界，以 Button 为例

`Id`、回调类型、`std::tuple<Children...>` 和用户自定义控件类型要在消费方实例化，它们的定义放在接口分区。量字、样式读取和绘制一次按钮只需要标签，这些操作可以由静态库实现一次。下面的片段给出完整按钮结构；`Size`、`Policy`、`ChromeSlot` 等沿用前面分区提供的定义。

```cpp
// imgui_mk/modules/controls.cppm
export module mkui:controls;
import std;
import :types;
import :widget;

namespace Mk::wg2::detail {
    Size measureButton(const std::string& label);
    bool drawButton(const std::string& label);
}

export namespace Mk::wg2 {
    template<FixedString Id, class Click = std::function<void()>>
    requires std::invocable<Click&>
    struct Button {
        static constexpr auto id = Id;
        std::string label;
        Click onClick{};
        ChromeSlot chromeSlot{};

        Button() requires std::default_initializable<Click> = default;
        Button(std::string text, Click callback = {})
            : label(std::move(text)), onClick(std::move(callback)) {}

        template<class F>
        requires std::is_assignable_v<Click&, F&&>
        void setOnClick(F&& callback) {
            onClick = std::forward<F>(callback);
        }

        Size hint(const Size&) const { return detail::measureButton(label); }
        Policy policy() const { return {}; }

        void draw(const Rect&) {
            if (!detail::drawButton(label)) return;
            if constexpr (requires { onClick == nullptr; }) {
                if (onClick == nullptr) return;
            }
            onClick();
        }
    };

    template<FixedString Id, class F>
    auto makeButton(std::string label, F&& callback) {
        return Button<Id, std::decay_t<F>>{
            std::move(label), std::forward<F>(callback)
        };
    }
}
```

```cpp
// imgui_mk/src/buttons.cpp
module mkui;
import std;
import :controls;
import mkui_vendor.imgui;

namespace Mk::wg2::detail {
    bool drawButton(const std::string& label) {
        return ImGui::Button(label.c_str());
    }
}
```

`measureButton` 在实现单元里沿用现有的缓存文本宽度、`FramePadding`、`ItemInnerSpacing` 和帧高公式。上面两个后端函数的声明与模板在同一接口分区中，参数只使用框架和标准库类型。模板实例调用的符号由库提供。声明使用模块链接或外部链接，不能放进匿名命名空间。无需枚举用户可能使用的 `Id` 或 lambda 类型。

同样的分界适用于 `InputText<Id, N>`。固定容量数组属于模板，绘制函数接受 `std::span<char>`。动态字符串使用独立的实现入口，保留扩容、缓冲区回写和编辑回调的返回值。布局容器把 tuple 遍历和孩子的具体类型留在分区内，将原生 Begin/End、裁剪和滚动读写交给实现。每种原生作用域按自己的成功及退出规则配对。

#### 4. 优先消除会泄漏到接口的类型

| 现有写法 | 迁移方式 | 需要保留的行为 |
|---|---|---|
| `using Vec2 = ImVec2`、`optional<ImVec4>` | 定义框架 `Vec2`、`Vec4` 及颜色类型，转换只在实现中发生 | 成员访问、列表初始化、颜色通道和现有配色 |
| `ImGuiKey`、原生 Flags、整数颜色槽 | 使用框架枚举，在后端显式映射。补齐原快捷键入口支持的键位 | 快捷键与修饰键组合、控件默认值 |
| `ImFont*`、`ImFont**`、`ImTextureID` | 引入 `FontHandle`、`TextureHandle`，按窗口登记和解析 | 字体重装后解析新字体，窗口关闭时使句柄失效。应用提供的纹理保持原所有权 |
| `Canvas(ImDrawList*)`、`CachedGeometry` 中的原生顶点和索引 | `Canvas::window()` 返回框架画布，缓存数据随 `ChromeCold` 延迟分配，原生绘制列表只在当前帧使用 | 保留局部坐标和屏幕坐标、ID 栈、命中检测、复制语义与图集失效条件 |
| `ImGuiInputTextCallbackData*`、原生表格排序和多选状态 | 公开本次回调有效的编辑事件、排序描述、选择接口 | 输入光标、选区、编辑反馈，以及排序后选择仍指向原数据项 |
| `applyTheme(ImGuiContext*, ...)` 和窗口原生状态 | 以窗口或当前绘制作用域应用主题，原生上下文由窗口实现持有 | 各窗口独立换肤，关闭一窗后另一窗仍可接收输入 |

`window::Impl` 为引擎提供激活上下文、查询字号和重绘需求等内部操作。窗口实例由 `Mk::engine()` 管理，回调中新建的窗口在下一轮参与调度。`setCentralWidget<W>` 仍支持对同一对象幂等挂载。

#### 5. 第三方、测试、工具和程序入口

**随仓库编译的第三方 C++ 源码纳入迁移。** Dear ImGui 的核心、绘制、表格、控件、demo 及两个后端均列为任务。核心声明与定义需要有一致的模块归属。先在私有目标内整理 `imgui.h`、`imgui_internal.h`、`imconfig.h`、内嵌 stb 及后端 loader 的声明、配置宏和一次性实现宏，再逐个迁移实现单元。同一份 ImGui 声明只保留一种归属，避免旧头编译的函数和模块编译的函数产生不同符号。GLAD 的生成代码保留原生函数指针、调用约定和 C ABI，生成步骤一并记录模块改动，以便以后升级。迁移期间仍用到的 ImGui 文本头只进入后端实现的全局模块片段。最终 SDK 发布物移除这些头。

**gallery 和教程。** gallery 的页面、菜单、窗口和代码片段改为应用模块分区。把 `ImGuiKey_PageDown`、`ImGui::CloseCurrentPopup()`、`ImVec4` 等示例改为框架接口，页面上展示给读者的代码同步更新。教程每个可执行目标使用独立模块名，继续通过安装包的 `find_package(mkui)` 使用框架。已有教程中涉及旧控件状态字段的代码随对应接口迁移。

**测试和基准。** 将 `test/wg2_test_harness.h` 迁为仅测试目标可见的 `mkui_test_support`，公开帧驱动、鼠标与键盘注入、布局探针。后端白盒测试所需的原生上下文和数据通过专用测试适配实现获取。每个用例文件是 `mkui_tests` 的实现单元，可以使用以下文件头。用例对象文件直接编入 `unit_tests`，保留 GoogleTest 的静态注册。入口继续使用已有 `GTest::gtest_main`。`bench_wg2.cpp` 的计时、数据生成及命令行逻辑移入 `mkui_bench`。

```cpp
module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;
```

**程序入口。** C++23 对 `main` 的模块归属有专门限制。gallery、教程和基准的启动文件都使用命名模块与 `import std;`，业务逻辑放进各自的 `run()`。只保留一个普通导入翻译单元定义全局 `main`，每个可执行目标选用对应入口。这样“所有代码使用模块”也覆盖启动代码。如果规定每个翻译单元都必须写 `module 名称;`，则这条与项目自己定义可移植的 C++23 `main` 存在冲突，需由外部启动器提供入口。[C++23 的 main 规则](https://timsong-cpp.github.io/cppwp/n4950/basic.start.main)

```cpp
// gallery 的入口
import std;
import mkui_gallery;

int main() {
    return gallery::run();
}
```

#### 6. CMake 与安装包

建议将本次迁移的生产方和消费方构建基线统一为 **CMake 4.5、MSVC、Ninja**。仓库根工程目前要求 4.1.1，并设置了实验 UUID，教程工程最低为 3.25。迁移时同步更新两个入口及使用文档。CMake 4.5 对开启模块扫描的目标提供标准库模块支持，Ninja 生成器支持这条构建与安装链。开发者仍可在 Visual Studio 中打开 CMake 工程并选用 Ninja 预设。[CMake 4.5 发布说明](https://cmake.org/cmake/help/v4.5/release/4.5.html#languages) · [CMake 模块与生成器支持](https://cmake.org/cmake/help/v4.5/manual/cmake-cxxmodules.7.html#import-std-support)

根工程使用 `CMAKE_CXX_STANDARD 23`、`CMAKE_CXX_STANDARD_REQUIRED ON`、`CMAKE_CXX_EXTENSIONS OFF`。对项目目标开启 `CXX_SCAN_FOR_MODULES`，在公开库上声明 `target_compile_features(imgui_mk PUBLIC cxx_std_23)`。沿用项目的静态 CRT 配置，生产方和消费方按相同架构、工具集及 Debug/Release 配置构建。

下例显示文件集的可见性。示例列出代表文件，实际目标显式列出全部模块接口和实现。可把私有后端模块及对象直接编入同一 `imgui_mk` 静态目标，便于只发布框架接口。原仓库导出的 `Mk::imgui`、`Mk::glad` 若有直接消费方，发布说明需要列出其迁移路径。

```cmake
target_sources(imgui_mk
    PUBLIC
        FILE_SET api TYPE CXX_MODULES
        BASE_DIRS modules
        FILES modules/mkui.cppm modules/types.cppm modules/style.cppm
              modules/widget.cppm modules/layout.cppm modules/controls.cppm
              modules/events.cppm modules/window.cppm
    PRIVATE
        FILE_SET backend_modules TYPE CXX_MODULES
        BASE_DIRS backend
        FILES backend/imgui.cppm backend/glad.cppm
    PRIVATE
        src/buttons.cpp src/window.cpp src/draw_cache.cpp
)
set_target_properties(imgui_mk PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    EXPORT_NAME mkui
)

install(TARGETS imgui_mk EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    FILE_SET api DESTINATION share/mkui/modules
)
install(EXPORT mkuiTargets
    FILE mkuiTargets.cmake
    NAMESPACE Mk::
    CXX_MODULES_DIRECTORY modules
    DESTINATION lib/cmake/mkui
)
```

公开模块的文件集只导入标准库及其他公开分区。私有后端模块只能由实现单元导入，避免消费方构建公开模块时还需要后端源码。保留最终静态链接实际需要的 GLFW、系统库和包依赖。安装内容包括框架归档、公开模块源码、CMake 模块元数据以及包配置。消费方用自己的工具链生成匹配的 BMI，`.ifc` 不作为跨工具集分发契约。把现有 `Mk::mkui` 兼容别名和新导出名合并成一个确定的目标。[CMake 模块可见性](https://cmake.org/cmake/help/v4.5/manual/cmake-cxxmodules.7.html#module-visibility) · [CMake 安装导出](https://cmake.org/cmake/help/v4.5/command/install.html#install-export)

#### 7. 实施批次与完成条件

| 批次 | 交付内容 | 完成条件 |
|---|---|---|
| 1. 构建入口与基础接口 | 统一库及教程的 CMake 基线，建立 `mkui` 主接口、基础值类型、模块文件集 | 生产方和消费方都以 C++23 模块为入口 |
| 2. 第一条完整控件路径 | 迁移 `ChromeSlot`、公共控件协议、`Button`、`Label`、度量及缓存调用 | 从应用的自定义 ID 和闭包到库内绘制有完整路径，公开接口不依赖 ImGui |
| 3. 窗口与资源 | 同批迁移窗口、引擎、主题、字体、纹理和事件 | 多窗口生命周期和资源所有权均通过框架类型表达 |
| 4. 控件全集与后端 | 迁移布局、动态容器、输入、表格、多选、自绘、拖放，以及随库编译的第三方实现 | 项目各模块的依赖方向明确，SDK 接口及签名不出现原生 ImGui 类型 |
| 5. 所有消费端 | gallery、教程、测试夹具、用例、基准与示例片段切换到模块 | 实际使用与文档示例一致，工具和测试也显式使用 `import std;` |
| 6. 发布切换 | 收紧第三方依赖传播，安装模块源码和导出元数据，更新消费说明 | 对外只需 `find_package(mkui)`、`Mk::mkui`、`import mkui;` 和 `import std;` |

第一批选 `Button` 的原因是它同时覆盖了用户定义的编译期 ID、具体 lambda、运行时回调、控件状态、文本度量和后端绘制。把这条路径做通后，再迁移窗口和复杂控件，可以尽早确定跨模块调用和 SDK 包装方式。发布时应列出由旧头文件、ImGui 类型和直接访问 `Impl` 迁移到新接口的对应关系，并要求已有 C++ 二进制消费方重新编译。


#### 8. 实施状态（2026-12-11）

本文的六个批次已按顺序落地：模块基线、Button/Label 完整路径、窗口与资源、控件全集、消费端（gallery/教程/测试/基准）、
发布切换（安装导出 + 外部工程验证）均已完成，`import std;` 与 `import mkui;` 已是唯一入口形式。
与方案的两处有意偏差（ImGui/GLAD 仍是实现单元私有头而非私有命名模块；叶控件绘制经框架化后端入口保留在接口内联模板）
及验证证据见 [module-migration-report.md](#source-report)。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-cookbook"></a>

### 5.9 模块化手册

<details><summary>展开历史记录 · 类型和调用映射、迁移规则及示例</summary>

> **历史资料**　原文件 `docs/module-migration-cookbook.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

本文件记录把 `imgui_mk/include` 下的头文件迁移为 C++23 命名模块时的约定。
方案来源见[模块重构方案](#source-modules)，落地结构见 `imgui_mk/modules/` 和 `imgui_mk/src/`。

#### 1. 目录与目标

```
imgui_mk/modules/mkui.cppm                  export module mkui;（主接口，重导出全部分区）
imgui_mk/modules/types.cppm                 mkui:types     纯值类型（不依赖后端）
imgui_mk/modules/backend.cppm               mkui:backend   后端接口层（框架类型入/出，非公开语义）
imgui_mk/modules/style.cppm                 mkui:style     主题/字体/纹理/颜色
imgui_mk/modules/widget.cppm                mkui:widget    控件协议、drawWidget/layout、画布、度量
imgui_mk/modules/layout.cppm                mkui:layout    静态容器、动态容器、树/挂载、原生作用域容器
imgui_mk/modules/controls_atoms.cppm        mkui:controls_atoms
imgui_mk/modules/controls_input.cppm        mkui:controls_input
imgui_mk/modules/controls_display.cppm      mkui:controls_display
imgui_mk/modules/controls_container.cppm    mkui:controls_container
imgui_mk/modules/controls_composite.cppm    mkui:controls_composite
imgui_mk/modules/controls_dock.cppm         mkui:controls_dock
imgui_mk/modules/events.cppm                mkui:events    事件总线
imgui_mk/modules/window.cppm                mkui:window    window / UiPoster / UiContext
imgui_mk/modules/engine.cppm                mkui:engine    engine() / WindowHandle / WindowEndpoint
imgui_mk/modules/util.cppm                  mkui:util      i18n / motion / platform / mk::string
imgui_mk/src/*.cpp                          实现单元（module mkui; + 全局模块片段包含 imgui.h 等）
```

**硬约束**：`modules/*.cppm` 里不允许出现任何第三方头（ImGui/GLFW/GLAD/Windows SDK），
也不允许出现任何 `Im*` 类型名或 `ImGui::` 调用。需要原生能力时一律走 `backend::`。
CMake 的模块可见性检查会拦住「公开模块导入私有模块」，公开分区之间可以互相 import。

#### 2. 文件骨架

接口分区（新文件）：

```cpp
export module mkui:controls_atoms;
import std;
import :types;
import :backend;
import :style;
import :widget;

export namespace Mk::wg2 {
// 公开类型/模板/函数
} // namespace Mk::wg2
```

需要「非导出辅助函数」时（模板实例化时仍可解析）：

```cpp
export module mkui:controls_atoms;
import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2::detail {          // 不在 export 声明里 → 不导出、但模板可见
int atomHelper(int);
}

export namespace Mk::wg2 { /* ... */ }
```

实现单元（新 `src/xxx.cpp`）：

```cpp
module;
#include <imgui.h>
#include <imgui_internal.h>          // 仅在确需内部 API 时

module mkui;
import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2::detail {
int atomHelper(int v) { /* 可直接调 ImGui::* */ }
}
```

#### 3. 类型映射（公开接口一律用右侧）

| 旧（头文件里） | 新（框架类型） |
|---|---|
| `ImVec2` | `Mk::wg2::Vec2` |
| `ImVec4` | `Mk::wg2::Vec4` |
| `ImU32` | `Mk::wg2::Color32`（`std::uint32_t`） |
| `ImWchar` | `Mk::wg2::Glyph`（`std::uint16_t`） |
| `ImGuiID` / `ImGuiSelectionUserData` | `std::uint64_t` / `std::int64_t` |
| `ImFont*`、`ImFont**` | `FontHandle`（`.native` 为 void*） |
| `ImTextureID`、`ImTextureRef` | `TextureHandle`（`.id` 为 uintptr） |
| `ImDrawList*` | `Canvas`（`Canvas::window()`）或 `backend::NativeDrawList` |
| `ImGuiContext*` | `NativeContextHandle`（仅在实现单元/测试适配层传递） |
| `GLFWwindow*` | 不出现在公开接口；实现单元内部使用 |
| `ImGuiKey` | `Key`（`Key::PageDown` …） |
| `ImGuiCol` | `ColorSlot`（`ColorSlot::Text` …） |
| `ImGuiStyleVar` | `StyleVar`（float 用 `backend::PushStyleVarFloat`，Vec2 用 `PushStyleVarVec2`） |
| `ImGuiCond` | `Cond` |
| `ImGuiDir` | `Dir` |
| `ImGuiMouseButton` | `MouseButton` |
| `ImGuiMouseCursor` | `Cursor` |
| `ImGuiDataType` | `ScalarDataType` |
| `ImGuiInputTextCallbackData*` | `TextEditData*`（只在一帧回调期间有效） |
| `ImGuiTableSortSpecs*` | `backend::TableGetSortState() → SortState` |
| `ImGuiListClipper` | `ListClipper`（成员函数同名） |
| `ImGuiMultiSelectIO*`、`ImGuiSelectionBasicStorage` | `MultiSelectModel`（`begin/item/end/contains/setSelected`） |
| `ImGuiTextFilter` | `SearchFilter` |
| `ImGuiPayload*` | `DragDropPayload`（值类型，`operator bool`） |

标志位（`*Flags` 都是 `std::uint32_t` 别名，常量在命名空间里）：

| 旧 | 新 |
|---|---|
| `ImGuiWindowFlags_X` | `winflags::X`，类型 `WindowFlags` |
| `ImGuiChildFlags_X` | `childflags::X`，类型 `ChildFlags` |
| `ImGuiTabBarFlags_X` | `tabbarflags::X` |
| `ImGuiTabItemFlags_X` | `tabitemflags::X` |
| `ImGuiTableFlags_X` | `tableflags::X` |
| `ImGuiTableColumnFlags_X` | `tablecolflags::X` |
| `ImGuiTreeNodeFlags_X` | `treeflags::X` |
| `ImGuiSelectableFlags_X` | `selectableflags::X` |
| `ImGuiComboFlags_X` | `comboflags::X` |
| `ImGuiPopupFlags_X` | `popupflags::X` |
| `ImGuiColorEditFlags_X` | `coloreditflags::X` |
| `ImGuiInputTextFlags_X` | `inputtextflags::X` |
| `ImGuiSliderFlags_X` | `sliderflags::X` |
| `ImGuiDragDropFlags_X` | `dragdropflags::X` |
| `ImGuiMultiSelectFlags_X` | `multiselectflags::X` |
| `ImGuiHoveredFlags_X` | `hoveredflags::X` |
| `ImGuiButtonFlags_X` | `buttonflags::X` |
| `ImGuiInputTextFlags (类型)` | `InputTextFlags` |

#### 4. 调用映射

| 旧写法 | 新写法 |
|---|---|
| `ImGui::Foo(a, b)` | `backend::Foo(a, b)`（同名入口，签名已框架化，见 `modules/backend.cppm`） |
| `ImGui::GetStyle().ItemSpacing` | `backend::Style().itemSpacing`（`windowPadding/framePadding/itemInnerSpacing/alpha/frameRounding/childRounding/scrollbarSize/grabMinSize`） |
| `ImGui::GetIO().KeyCtrl` 等 | `backend::IO().keyCtrl / .keyShift / .keyAlt / .mousePos / .mouseDelta / .deltaTime / .framerate / .mouseWheel / .displaySize / .wantCaptureMouse` |
| `ImGui::GetWindowDrawList()->AddRectFilled(...)` | `backend::DrawRectFilled(backend::WindowDrawList(), a, b, col, rounding)` 或 `Canvas::window().rectFilled(...)` |
| `ImGui::CalcTextSize(s)` | `backend::CalcTextSize(s)`（返回 `Vec2`） |
| `ImGui::PushFont(f, f->LegacySize)` | `backend::PushFont(f)` 或 `FontScope scope(f)` |
| `ImGui::Text("%s", s.c_str())` | `backend::TextUnformatted(s)`；格式化文本用 `std::format` 后 `backend::TextRaw(...)` |
| `ImGui::TextDisabled(...)` / `TextColored` | `backend::TextDisabled(...)` / `backend::TextColored(color, text)` |
| `ImGui::SetTooltip("%.*s", ...)` | `backend::SetTooltip(text)` |
| `ImGui::InvisibleButton(id, size, flags)` | `backend::InvisibleButton(id, size, buttonflags::N)` |
| `ImGui::Combo(...)` | `backend::Combo(...)`（签名同名单的框架化版本） |
| `ImGui::BeginTable(...)` 等 | `backend::BeginTable(...)` |
| `ImGui::TableGetSortSpecs()` | `backend::TableGetSortState()` 返回 `SortState{ dirty, specs[] }` |
| `ImGui::BeginMultiSelect(...)` | `MultiSelectModel::begin()` |
| `ImGui::BeginDisabled(true)` | `backend::BeginDisabled(true)` |
| `ImGui::SetNextWindowSize(size, ImGuiCond_Always)` | `backend::SetNextWindowSize(size, Cond::Always)` |
| `ImGui::PushStyleColor(ImGuiCol_Text, c)` | `backend::PushStyleColor(ColorSlot::Text, c)` |
| `ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, v)` | `backend::PushStyleVarFloat(StyleVar::FrameRounding, v)` |
| `ImGui::PushID(...)` / `PopID()` | `backend::PushID(...)` / `backend::PopID()` |
| `ImGui::GetMainViewport()->Pos/Size` | `backend::MainViewportPos()` / `MainViewportSize()` |
| `ImGui::IsMouseHoveringRect(a, b)` | `backend::IsMouseHoveringRect(a, b)` |

其余 `ImGui::` 名字在 `backend.cppm` 里能找到对应声明（同名、参数框架类型）。
如果确实缺一个入口：在本分区的**非导出** `namespace Mk::wg2::detail` 里声明，
在自己的 `src/<分区>_impl.cpp`（`module mkui;` + 全局模块片段 include imgui.h）里实现。

#### 5. 迁移规则

1. 头文件 `#pragma once`、所有 `#include` 删除；等价能力来自 `import std;` 与分区 import。
2. 原有的 `namespace Mk::wg2 { ... }` 改为 `export namespace Mk::wg2 { ... }`；
   嵌套写法 `namespace Mk { namespace wg2 {...} }` 展平为 `export namespace Mk::wg2`。
3. 保留原有注释、结构、逻辑与性能特征（度量缓存、迟销毁、幂等挂载等行为不得改变）。
4. 公开签名里不能出现任何原生类型；内部成员若需要原生状态，用前面表格的句柄类型或 opaque pimpl。
5. 头文件里的 `inline` 函数可以继续内联实现（调用 `backend::` 函数即可）；需要 ImGui 的直接实现时放到实现单元。
6. `static` 局部变量、`thread_local`、计数器等保留原语义（模块接口里的 inline 函数只有一份实例）。
7. 宏（`FLT_MAX`、`EXIT_FAILURE` 等）不可用：改用 `std::numeric_limits<float>::max()`、
   `std::exit(std::exit_value)` 或字面量；确需宏时在实现单元的全局模块片段里 include 对应 C 头。
8. 字符串参数用 `std::string_view`；需要空终止的场景在实现单元里 `std::string copy(s)`。
9. 容器/控件模板保持原模板参数与 `at<>` 路径访问接口不变。
10. 不要修改 `types.cppm` / `backend.cppm` / `widget.cppm` / `style.cppm`（由 lead 维护）；
    需要新类型时在本分区内定义（或向 lead 报告）。

#### 6. 参考样例（atoms）

```cpp
export namespace Mk::wg2 {
template<FixedString Id>
struct Label {
	static constexpr auto id = Id;
	std::string text;
	std::function<std::string()> textFn;
	std::optional<ColorSlot> textColor;

	Size hint(const Size&) const {
		if (textFn) { const std::string shown = textFn(); const Vec2 s = detail::cachedTextSize(shown); return Size{s.x, s.y}; }
		const Vec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (textFn) text = textFn();
		std::optional<FontScope> font;                       // 需要时
		if (textColor) backend::PushStyleColor(*textColor, backend::GetStyleColorVec4(*textColor));
		if (r.w > 0.0f && detail::cachedTextSize(text).x > r.w) backend::TextUnformatted(detail::ellipsize(text, r.w));
		else backend::TextUnformatted(text);
		if (textColor) backend::PopStyleColor();
	}
	std::uint64_t cacheSignature() const {
		if (textFn) return 0;
		return detail::hashText(text) ^ (static_cast<std::uint64_t>(textColor ? static_cast<int>(*textColor) + 1 : 0) * 2654435761ull);
	}
	ChromeSlot chromeSlot{};
};
}
```

注意：`backend::GetStyleColorVec4(slot)` 返回 `Vec4`；`Color32` 与 `Vec4` 互转用
`color(...)` / `toVec4(...)`（`mkui:style` 提供）。

#### 7. 验收

- `modules/*.cppm` 中 `grep Im` 不应命中任何 `ImVec2/ImGui::/ImGuiXxx`（注释里的历史说明可保留）。
- 迁移完成后由 lead 统一编译 `imgui_mk` 目标，并跑 \`ctest\`。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)

<a id="source-report"></a>

### 5.10 模块化实施报告

<details><summary>展开历史记录 · 历史交付与验收记录</summary>

> **历史资料**　原文件 `docs/module-migration-report.md`。本节保留当时的接口、限制及决策，当前约定见[新设计](../mkui-design.md)。

> 依据 [imgui-header-refactor.md](#source-modules) 与
> [module-migration-cookbook.md](#source-cookbook) 实施。
> 结论日期：2026-12-11。验证环境：Windows、MSVC 19.52（工具集 v14.52）、CMake 4.5.1、Ninja。

#### 1. 结果摘要

| 维度 | 状态 |
|---|---|
| 应用入口 | `import std;` + `import mkui;`，链接 `Mk::mkui`（主接口与 16 个分区接口单元，7,804 行） |
| 公开接口 | 不出现任何原生 ImGui/GLFW/GLAD/Windows 类型；SDK 不安装任何第三方头文件 |
| 后端所有权 | 唯一接触原生头文件的 19 个模块实现单元（3,417 行），在全局模块片段里 include |
| 构建 | CMake 4.5 + Ninja + `CXX_MODULES` 文件集；全新目录 209 个构建步骤通过 |
| 测试 | `unit_tests` 207 个用例 / 15 个 suite 全绿；`mkui_smoke` 冒烟通过（8/8 ctest） |
| gallery | 模块应用 `mkui_gallery`（:app/:content/:pages/:snippets 4 个分区）构建、链接、启动出帧通过 |
| 教程 | 15 课各自独立模块 `mkui_tutorial.lessonNN` + 普通 main 启动 TU，经 `find_package(mkui)` 全部构建通过 |
| 安装包 | `share/mkui/modules/*.cppm` + `lib/*.lib` + `lib/cmake/mkui` + `docs/`，无 include 头树 |
| 外部消费方 | 独立工程 `find_package(mkui REQUIRED)` + `import std; import mkui;` 构建并运行通过 |
| 旧头文件 | 44 个头文件 + 旧测试夹具全部删除（git 与 `out/snapshot-before-modules/` 可恢复） |

#### 2. 目录与分区落地

```
imgui_mk/
  modules/                    公开模块接口单元（安装进 share/mkui/modules）
    mkui.cppm                 export module mkui;（重导出全部）
    types.cppm                mkui:types     纯值类型/坐标/颜色/键位/句柄/标志位/Chrome 状态槽
    backend.cppm              mkui:backend   后端接口层（框架类型入/出，非公开语义）
    style.cppm                mkui:style     Theme/字体/纹理/颜色工具
    widget.cppm               mkui:widget    控件协议、drawWidget/layout、Canvas、度量、几何缓存
    layout.cppm               mkui:layout    VBox/HBox/Grid/Wrap/Overlay + 动态容器 + 原生作用域容器
    controls_atoms.cppm       mkui:controls_atoms
    controls_input.cppm       mkui:controls_input
    controls_display.cppm     mkui:controls_display
    controls_container.cppm   mkui:controls_container
    controls_composite.cppm   mkui:controls_composite
    controls_dock.cppm        mkui:controls_dock
    controls.cppm             mkui:controls（重导出上面 6 个物理分区）
    events.cppm               mkui:events    EventBus / ThemeChanged
    window.cppm               mkui:window    window(pimpl)/UiPoster/UiContext
    engine.cppm               mkui:engine    engine()/WindowHandle/WindowEndpoint
    util.cppm                 mkui:util      mk_string/i18n/motion/platform
  src/                       19 个实现单元（唯一 include imgui.h/glad/GLFW/windows.h 的地方）
apps/gallery/
  modules/mkui_gallery.cppm + gallery_app/content/pages/snippets.cppm
  src/main.cpp（普通启动 TU）+ gallery_run.cpp（实现单元）
test/
  modules/mkui_test_support.cppm（夹具）+ mkui_tests.cppm（用例主接口）+ mkui_bench.cppm
  src/mkui_test_support_impl.cpp；32 个 *_test.cpp 都是 mkui_tests 的实现单元
tutorials/
  modules/lesson00..13/99.cppm（每课一个模块）+ src/tutorialNN_*.cpp（普通 main TU）
examples/hello_modules/     最小消费方示例
```

##### 依赖方向（单向）

`types → backend → style → widget → layout → controls_* → events/window → util`

公开模块只导入标准库和其它公开分区；CMake 的「公开模块不得依赖私有源提供的模块」检查在
配置阶段强制这条规则（实测会直接报 `requires the :xxx module which is provided by a private source`）。

#### 3. 关键实现机制

##### 3.1 后端接口层（`mkui:backend`）

- 所有原生入口以**框架类型**重新声明（`Vec2/Vec4/Color32/ColorHandle/Key/ColorSlot/*Flags`），
  实现分散在 `src/backend_core|draw|widgets|scope|input.cpp`，在那里做
  `static_cast` 级别的标志位映射与字符串适配。
- 接口分区的 inline 模板直接调用 `backend::Xxx(...)`；这些声明不导出但**可被模板实例化引用**
  （模块可达性），消费方 `import mkui` 后实例化模板仍能链接到库内符号（已由探针与 gallery/教程验证）。
- 分区内部的少量原生缺口（如 draw list 画贴图、带关闭按钮的折叠头、Win32 文件对话框）
  用「非导出 `namespace Mk::wg2::detail` 声明 + 同名实现单元」补齐，避免撑大公共后端。

##### 3.2 公开 API 类型替换

| 迁移前 | 迁移后 |
|---|---|
| `ImVec2 / ImVec4 / ImU32` | `Vec2 / Vec4 / Color32` |
| `ImFont*` / `ImTextureID` | `FontHandle` / `TextureHandle` |
| `ImGuiKey` / `ImGuiCol` / `ImGuiStyleVar` | `Key` / `ColorSlot` / `StyleVar` |
| `ImGuiWindowFlags` 等 16 组标志位 | `WindowFlags` 等类型 + `winflags::/tableflags::/…` 常量 |
| `ImGuiInputTextCallbackData*` | `TextEditData*`（回调期间有效） |
| `ImGuiTableSortSpecs*` | `SortState`（`backend::TableGetSortState()`） |
| `ImGuiListClipper / ImGuiTextFilter / ImGuiSelectionBasicStorage` | `ListClipper / SearchFilter / MultiSelectModel` |
| `ImGuiPayload*` | `DragDropPayload`（值类型） |
| `GLFWwindow*`（`getHandle()`） | `nativeWindowHandle() -> std::uintptr_t`（仅诊断） |
| `applyTheme(ctx, theme)` | `applyTheme(theme)`（作用于当前绘制上下文；窗口实现用 `detail::applyThemeToContext`） |

##### 3.3 CMake

- 根工程 `cmake_minimum_required(VERSION 4.5)`、强制 Ninja（`import std` 只支持 Ninja）、
  `CMAKE_CXX_STANDARD 23`；`imgui_mk` 目标用 `PUBLIC FILE_SET api TYPE CXX_MODULES BASE_DIRS modules`
  列出全部接口单元，`CXX_SCAN_FOR_MODULES ON`、`EXPORT_NAME mkui`。
- 安装：`install(TARGETS imgui_mk ... FILE_SET api DESTINATION share/mkui/modules)` +
  `install(EXPORT mkuiTargets ... CXX_MODULES_DIRECTORY modules)`；`imgui/glad` 只导库与链接关系，
  不再导出 `INTERFACE_INCLUDE_DIRECTORIES`。
- `mkuiConfig.cmake` 统一强制消费方静态 CRT（/MT、/MTd），并 `find_dependency(glfw3)`。

#### 4. 与方案批次的对照

| 方案批次 | 状态 | 说明 |
|---|---|---|
| 1. 构建入口与基础接口 | ✅ | 模块基线、`mkui` 主接口、`mkui:types`、文件集与安装导出全部落地 |
| 2. 第一条完整控件路径 | ✅ | Button/Label 从编译期 Id + lambda 回调到库内绘制全通（smoke/loop 测试覆盖） |
| 3. 窗口与资源 | ✅ | window/引擎/主题/字体/纹理/事件同批迁移；共享句柄、每窗口上下文、关闭顺序、DPI 自适应保留 |
| 4. 控件全集与后端 | ✅（后端策略有偏差，见 §5） | 布局/动态容器/输入/表格/多选/自绘/拖放全部迁移；原生类型不出现在公开签名 |
| 5. 所有消费端 | ✅ | gallery/15 课教程/夹具/207 用例/基准全部切模块 |
| 6. 发布切换 | ✅ | SDK 只含模块源码 + 库 + CMake 元数据 + 文档；外部工程 `find_package(mkui)` 验证通过 |

#### 5. 与方案的偏差（有意取舍）

1. **Dear ImGui / GLAD 没有做成 `mkui_vendor.*` 私有命名模块**，而是继续以「只有实现单元能 include 的头」
   形式存在。原因：CMake 强制公开模块不能 import 私有后端模块；而把 imgui.h/imgui_internal.h 真正
   改造成模块接口单元需要拆分全部宏/内联/后端源，风险远高于收益，且对「公开接口不出现 ImGui 类型」
   这一目标没有额外帮助。当前约束由目录与构建结构保证：`modules/` 的编译命令行没有第三方 include 路径，
   新增 include 会立刻编译失败。
2. **叶控件的绘制实现保留在接口分区的 inline 模板里**（经由框架类型化的 `backend::` 入口调用原生），
   未按方案示例把每个控件的度量+绘制整段移进实现单元。这样行为可与旧实现逐行对照、测试与维护成本低；
   公开签名同样不出现原生类型。容器类控件仍按方案把 Begin/End、裁剪、滚动等原生作用域交给后端。
3. **`mkui:controls` 拆成 6 个物理分区**（方案允许「按输入、容器、表格等拆物理文件时，可再建接口分区，
   由此分区重导出」）。
4. **窗口内部状态由 `window::Impl` 封装**。后续引擎迁移统一了窗口入口，应用通过
   `Mk::engine().create<Screen>()` 创建屏幕。测试仍可给内部调度循环注入假窗口与时钟。
5. **公开 API 的少量签名变化**（消费方需要知道）：
   - `WidgetStyle::font`：`std::optional<ImFont*>` → `std::optional<FontHandle>`；
   - `Label::textColor`：`int`（ImGuiCol 索引）→ `std::optional<ColorSlot>`；
   - `InvisibleButton::flags`、`TabBar::flags` 等改框架标志位类型与常量命名空间；
   - `window::addShortcut(ImGuiKey,…)` → `addShortcut(Key,…)`；
   - `setExtraGlyphs` 接收 `std::span<const Glyph>`；`window::getHandle()` 移除（改 `nativeWindowHandle()`）；
   - `applyTheme(ctx, theme)` → `applyTheme(theme)`。
6. **MSVC 编译器问题规避**：在「类模板的静态成员函数模板」中对推导类型参数直接写
   `if constexpr (requires { tab.open; })` 会被 MSVC 19.52 错误求值为 false（同一判据放到
   命名空间作用域的命名 concept 里结果为 true）。`controls_container` 的 `closeButtonWidth`
   因此改用命名 concept；新增类似探测时请沿用此写法（见该文件注释）。

#### 6. 验证证据（可复现命令）

```bash
# 全新构建 + 全部测试（MSVC 环境由 VsDevCmd.bat 提供）
cmake -S . -B out/final -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/final --parallel 12          # 209 步全部成功
ctest --test-dir out/final/test --output-on-failure   # 8/8 passed（unit_tests 207 用例）

# 安装 + 外部消费方
cmake --install out/final --prefix out/install/final
cmake -S out/consumer -B out/consumer/build -G Ninja -DCMAKE_PREFIX_PATH=<repo>/out/install/final
cmake --build out/consumer/build --parallel 12 && out/consumer/build/app.exe
# → consumer ok: theme fontSize=18 border=(0.50)

# 教程工程（每课一个模块，经 find_package(mkui)）
cmake -S tutorials -B out/tutorials-build -G Ninja -DMKUI_ROOT=<repo>/out/install/final
cmake --build out/tutorials-build --parallel 12     # tutorial00..13 / tutorial99 全部链接成功
```

#### 7. 已知限制 / 后续可做

1. `imgui/`、`glad/` 仍按源码随仓库编译；若要做「真·vendor 模块」，建议先把 imgui 的宏与内联声明
   拆成 `imgui_macros.h` + 接口单元，并同步修改仓库内 imgui 源文件的 include（升级 ImGui 时需重做）。
2. 控件绘制仍在接口内联模板中；若未来要减小 BMI 体积，可按方案 §3 把原子的 draw/hint 抽成
   `detail::drawXxx` 实现单元函数（每条路径已有测试覆盖，可分批做）。
3. 跨工具集分发仍是源码级（消费方自行生成 BMI），符合方案「`.ifc` 不作为跨工具集分发契约」。
4. 未做真实多显示器/DPI 场景的自动化验证（window_impl 已通过 gallery 启动冒烟与符号闭包检查）。

</details>

[返回旧设计索引](#archive) · [查看新设计](../mkui-design.md)
