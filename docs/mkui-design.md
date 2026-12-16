# MKUI 引擎与 UI 框架设计

**2026-12-14 · C++23 · SDL3 · Vulkan 异步渲染**

本设计说明窗口、控件和渲染资源的所有权，以及跨模块组装布局、跨窗口通信和交付 SDK 的方式。第 15 节列出验收标准，[验收范围](mkui-acceptance.md)区分已有结果和仍需实机检查的场景。

> 逻辑窗口 `Mk::window` 创建并拥有控件树。业务类保存强类型视图，例如 `CounterUI::View window;`。构造函数、按钮回调、消息处理函数和其他成员函数都能通过 `window["value"_id]` 访问同一控件。引擎负责装配、调度、绘制和清理。切换内嵌与浮动时保留原实例、控件树和视图。

## 阅读方式

| 标记 | 含义 |
|---|---|
| **【设计】** | 结构、公开接口与运行行为 |
| **【约定】** | 业务代码和框架共同遵守的命名、时序与所有权规则 |
| **【边界】** | 空间不足、内容失效、模式切换和资源回收等情况的处理规则 |

**历史资料**　[设计取舍](archive/mkui-legacy.md#retained) · [废弃机制](archive/mkui-legacy.md#retired) · [原始资料索引](archive/mkui-legacy.md#archive)

**目录**

| 应用开发 | 引擎实现 | 工程与验收 |
|---|---|---|
| [1. 设计边界](#scope) | [6. UI 树与数据结构](#tree) | [13. SDL3 与 Vulkan](#render) |
| [2. 单窗口完整示例](#counter) | [7. 布局与输入](#layout) | [14. 工程与 SDK 约定](#engineering) |
| [3. 工作台与子窗口](#workspace) | [8. 停靠、浮动与持久化](#docking) | [15. 验收与性能度量](#acceptance) |
| [4. Builder 与视图](#builder) · [分模块 UI](#modular-ui) | [9. 生命周期与资源](#lifetime) | [16. 维护与变更检查](#review) |
| [5. API 与使用约定](#api) | [10. 通信](#messages) · [11. 增量布局](#dirty) · [12. 线程与调度](#scheduler) | [验收范围](mkui-acceptance.md) |

**开发约定速查**

| 写业务时遇到的问题 | 统一做法 |
|---|---|
| 怎样声明视图类型 | 布局模块在 `layout()` 定义后写 `using View = decltype(layout())::View;`。见[强类型视图](#typed-view) |
| 谁负责初始化 | 业务类声明 `CounterUI::View window;`，在成员初始化列表写 `window(w.mountLayout(CounterUI::layout()))`，再显式连接业务 |
| 其他成员函数如何访问控件 | 在函数内写 `using namespace Mk::ui;`，再用 `window["buttons"_id]["add"_id]`。编译期检查每一级路径和最终控件类型 |
| 能否把控件直接放在窗口上 | 可以。单个标签或按钮也可以作为根，使用对应视图的 `root()` 操作它 |
| 一扇窗口能否挂多个布局 | 可以。每个直接内容项有自己的视图，按业务语义命名。见[挂载示例](#mount-layout) |
| 一个窗口的 UI 怎样拆到多个文件 | 按功能区域拆分 `layout()` 和 `bind()`，由上层组合布局、传入子树，窗口统一挂载。见[拆分约定](#modular-ui)和[完整多文件示例](#modular-counter) |
| 怎样设置父窗口 | 通过父句柄的 `createChild` 创建，明确指定内嵌位置或浮动参数 |
| 控件怎样取得所属窗口 | 从已挂载节点查询 `node.window()`。业务窗口在构造时直接接收 `Mk::window&` |
| 谁负责删除资源 | 逻辑窗口释放控件树，业务实例释放自有资源。借用关系先解除，GPU 资源等待安全回收 |
| 后台如何更新 UI | 后台向 `Sender<M>` 投递值消息，UI 线程在 `onMessage` 中修改受控属性 |
| 是否每帧扫描整棵树 | 不需要。按原生宿主和可见区域生成帧，复用有效测量与布局，保留必要的交互提交 |
| 改动后要检查哪些行为 | 按[第 16 节](#review)定位相关模块、场景和用例 |

<a id="scope"></a>

## 1. 设计边界

### 1.1 一套引擎、一棵树、两种窗口承载方式

**【设计】** 应用通过 `Mk::engine()` 获取全局唯一引擎。引擎拥有所有窗口实例，UI 树记录它们和控件的层级关系。程序入口创建顶层窗口，已有窗口创建自己的子窗口。创建子窗口时必须写明 `Embedded` 或 `Floating`。

| 概念 | 职责 | 身份及寿命 |
|---|---|---|
| 业务窗口 `T` | 持有模型、控制器、业务资源和强类型视图，建立业务绑定 | 在稳定地址构造一次，关闭时在控件树清理完成后析构 |
| 逻辑窗口 `Mk::window` | 独占本窗的各棵控件树，提供布局、事件、显示和调度服务 | 引擎将本窗引用 `w` 传给业务构造函数，每个根从创建到销毁保持地址稳定 |
| 强类型视图 `CounterUI::View` | 将 `window[]` 转发给特定根，将 `window.setTitle(...)` 等操作转发给所属逻辑窗口 | 业务类按值保存，借用目标，复制和销毁视图都不改变控件或窗口的寿命 |
| 原生宿主 | 管理 SDL 窗口、输入上下文、帧调度与 Vulkan 呈现目标 | 每个顶层窗口和浮动窗口各有一份。内嵌窗口使用最近的原生宿主 |
| 窗口句柄 `WindowHandle<T>` | 在 UI 线程定位和操作具体实例 | 复制不延长实例寿命 |
| 消息发送端 `Sender<M>` | 按值发送特定类型的消息 | 绑定目标实例及代次，可交给后台线程 |

同一类型允许多开。标题只用于显示。同名重开、地址复用和注册槽复用都不能使旧句柄重新生效。窗口间依赖通过入口连接，框架核心不导入业务模块。

~~~text
                         Mk::engine()
                              │
        ┌─────────────────────┼──────────────────────┐
        │                     │                      │
  实例注册与统一 UI 树      输入与消息派发          渲染资源管理
        │                     │                      │
   逻辑窗口与控件  ◀────── UI 主线程 ────不可变帧────▶ 渲染线程
                              ▲                      │
                     业务服务投递消息          Vulkan 提交与呈现
~~~

### 1.2 唯一入口

**【约定】** 应用入口创建窗口、连接动作、显示窗口并进入主循环。引擎通过 `explicit T(Mk::window& w)` 构造业务对象。构造参数 `w` 负责接收布局描述，`w.mountLayout(...)` 按值返回与描述匹配的 `View`。业务类把它直接存为成员 `window`，在构造函数体中绑定事件。单个控件、布局和页簿共用这一入口。独立业务子窗口通过父句柄的 `createChild<T>(...)` 创建。

<a id="counter"></a>

## 2. 单窗口完整示例

**【设计】** 下面一个源文件包含模型、布局、事件、窗口和程序入口。`CounterUI` 定义布局及其 `View` 类型。`Counter` 在成员初始化列表中取得视图。构造函数返回后，`refresh()` 仍能直接写入 `window["value"_id].text`。

同一个计数器拆成多个 C++23 模块的写法见[第 4.5 节](#modular-counter)。两个版本各自独立，使用同一套构造、挂载和绑定规则。

~~~cpp
import std;
import mkui;

namespace CounterUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id)
            .margin(20)
            .spacing(12)
            .children(
                label("title"_id, "计数器"),
                label("value"_id, "0"),
                row("buttons"_id)
                    .margin(0)
                    .spacing(8)
                    .children(
                        button("add"_id, "增加"),
                        button("sub"_id, "减少"),
                        button("reset"_id, "重置")
                    )
            );
    }

    using View = decltype(layout())::View;
}

struct CounterModel {
    std::int64_t value{};

    void add() {
        if (value < std::numeric_limits<std::int64_t>::max()) ++value;
    }
    void sub() {
        if (value > std::numeric_limits<std::int64_t>::min()) --value;
    }
    void reset() { value = 0; }
};

class Counter {
public:
    explicit Counter(Mk::window& w)
        : window(w.mountLayout(CounterUI::layout())) {
        init();
        refresh();
    }

    void setTitle(std::string text) {
        using namespace Mk::ui;
        window.setTitle(text);
        window["title"_id].text = std::move(text);
    }

private:
    CounterModel model;
    CounterUI::View window;

    void init() {
        using namespace Mk::ui;
        window["buttons"_id]["add"_id].onClick([this] {
            model.add();
            refresh();
        });
        window["buttons"_id]["sub"_id].onClick([this] {
            model.sub();
            refresh();
        });
        window["buttons"_id]["reset"_id].onClick([this] {
            model.reset();
            refresh();
        });
    }

    void refresh() {
        using namespace Mk::ui;
        window["value"_id].text = std::to_string(model.value);
    }
};

int main() {
    auto& en = Mk::engine();
    auto counter = en.create<Counter>("计数器");
    counter.show();
    return en.run();
}
~~~

模型只依赖标准库，增减在有符号整数边界停止。`setTitle` 演示了同一个成员的两种用途。`window.setTitle(text)` 修改窗口标题，`window["title"_id].text` 修改客户区里的标签。三个按钮只捕获本窗业务对象，点击时由 `refresh()` 通过成员视图更新数值。

| 时刻 | 谁执行 | 已经完成的工作 |
|---|---|---|
| 编译期 | 编译器 | `decltype(layout())::View` 确定视图类型，检查静态 ID、控件类型和属性访问。此处不执行 `layout()` |
| 成员初始化 | C++ | 按声明顺序先构造 `model`，再求值 `CounterUI::layout()` 生成一份描述 |
| `w.mountLayout(...)` | 逻辑窗口 | 构造根及子项，写入初值，登记待提交的位置，返回视图以初始化成员 `window` |
| 构造函数体 | 业务 | `init()` 绑定按钮，`refresh()` 显示初值。两者都能使用已就位的视图 |
| 业务构造成功后 | 引擎 | 提交挂载、建立父关系、装配页面，发布可查找的实例 |
| 点击后 | 业务与属性系统 | 修改模型和数值文本，按影响范围更新布局与绘制，沿用同一棵树 |

<a id="workspace"></a>

## 3. 工作台与子窗口

### 3.1 一次声明窗口层级

**【设计】** 下列入口使用应用模块中的窗口类型。所有类型遵守第 2 节的构造协议。工作台以固定高度的工具栏为自己的布局根，保存 `ToolbarUI::View window;`。编辑器占用其下方的剩余区域。工具栏的挂载和消息更新见[第 10 节](#messages)。

~~~cpp
int main() {
    auto& en = Mk::engine();
    auto app = en.create<App>("示例工作台");

    auto nav = app.createChild<Navigation>("导航", Mk::Embedded::left(240));
    auto editor = app.createChild<Editor>("编辑器", Mk::Embedded::fill());
    auto inspector = app.createChild<Inspector>("属性", Mk::Embedded::right(320));
    auto log = app.createChild<Log>("日志", Mk::Embedded::bottom(200));

    auto training = app.createChild<Training>(
        "模型训练", Mk::Floating().size(800, 600).center());
    auto settings = training.createChild<Settings>(
        "训练参数", Mk::Floating().size(480, 360).center().modal());
    auto monitor = en.create<Monitor>("独立监视器");

    app.get()->openTraining = [training] { training.show(); };
    training.get()->openSettings = [settings] { settings.show(); };
    training.get()->status = app.endpoint<SetStatus>();
    training.get()->log = log.endpoint<AppendLog>();

    nav.show();
    editor.show();
    inspector.show();
    log.show();
    app.show();
    monitor.show();
    return en.run();
}
~~~

这里 `openTraining` 与 `openSettings` 是应用声明的动作。`SetStatus` 和 `AppendLog` 的定义见[第 10 节](#messages)。训练窗和参数窗等到相应按钮被点击时才显示。两者按[第 9 节](#lifetime)登记关闭时隐藏的策略，以便重复打开同一实例。独立监视器没有业务父窗口。

~~~text
Engine
├── 工作台 App                                  原生宿主 A
│   ├── toolbar                                 普通布局
│   │   ├── open                                按钮
│   │   ├── save                                按钮
│   │   └── status                              状态标签
│   ├── Navigation                              内嵌，使用 A
│   ├── Editor                                  内嵌，使用 A
│   │   └── root → timeline → play              控件路径
│   ├── Inspector                               内嵌，使用 A
│   ├── Log                                     内嵌，使用 A
│   └── Training                                浮动，原生宿主 B
│       ├── root → progress                     控件路径
│       └── Settings                            浮动，原生宿主 C，模态
└── 独立监视器 Monitor                          原生宿主 D
~~~

### 3.2 层级、布局和通信分别回答什么问题

| 问题 | 例子 | 决定因素 |
|---|---|---|
| 关闭工作台时哪些实例结束 | 导航、编辑器、属性、日志、训练和参数窗全部结束，监视器继续运行 | UI 树祖先关系 |
| 谁给属性窗口分配矩形 | 工作台预留右侧 320 个逻辑单位 | 内嵌位置和尺寸约束 |
| 谁生成属性面板的 GPU 帧 | 停靠时由工作台合成，浮动后由新宿主独立提交 | 当前承载方式 |
| 训练完成通知谁 | 工作台和日志各自收到一条消息 | 入口交给训练窗口的发送端 |
| 哪个窗口收到键盘输入 | 原生焦点窗口内当前获得焦点的逻辑窗口 | 输入路由、模态范围和焦点路径 |

点击工具栏的按钮打开训练窗口不会把训练窗口挂到按钮下。训练窗口向日志发送消息也不改变两者的父子关系。

<a id="builder"></a>

## 4. Builder、强类型视图、页面与分模块 UI

<a id="typed-view"></a>

### 4.1 从布局描述推导强类型视图

**【设计】** `Mk::ui` 提供链式布局函数和 `_id` 字面量后缀。每种可挂载的描述都提供嵌套类型 `View`。无参主布局在所属模块中声明一次 `using View = decltype(layout())::View;`。例如 `CounterUI::View` 表示从计数器布局根开始访问的视图，内部具体控件类型和模板参数由框架推导。

| 业务代码 | 含义 |
|---|---|
| `Mk::window& w` | 引擎传入的逻辑窗口。负责创建并持有本窗的控件树 |
| `CounterUI::View window;` | 业务成员。类型由布局决定，运行时绑定本次挂载创建的根和所属逻辑窗口 |
| `window(w.mountLayout(CounterUI::layout()))` | 在成员初始化列表中创建一次布局并取得视图，无需额外查找 |
| `window["buttons"_id]["add"_id]` | 从根开始依次取直接子项，返回真实按钮的引用。布局根自己的 ID 不写入路径 |
| `window.root()` | 返回当前根本身的引用。可用于单个按钮、标签或根的资源 |
| `window.setTitle(text)`、`window.show()`、`window.hide()`、`window.requestClose()` | 由视图转发给所属逻辑窗口，作用于整个窗口 |

**【约定】** 编译器依据布局结构确定每一级的子项类型，展开为静态下标访问。写成 `window["add"_id]` 会因根下缺少该直接子项而编译失败。对第 2 节的数值标签调用 `onClick` 也会因类型不匹配而编译失败。根身份和代次在运行时校验，静态路径无需字符串搜索或哈希查找。

`layout()` 的完整定义应放在别名之前。`decltype` 只参与类型推导。真正调用 `layout()` 时生成一次性描述，逻辑窗口消费描述，在稳定存储中构造根及子项。后续帧直接使用现有控件。生成模板、底层存储及初值写入过程由框架封装。

| 声明 | 真实结构及行为 |
|---|---|
| `column("id"_id).children(...)` | 纵向布局，按声明顺序持有子控件元组 |
| `row("id"_id).children(...)` | 横向布局，和纵向布局复用主轴求解规则 |
| `overlay("id"_id).children(...)` | 叠放布局，按声明顺序从底到顶提交 |
| `card("id"_id).child(child)` | 单子项容器，区分外边距和内边距 |
| `label("id"_id, text)`、`button("id"_id, text)` | 设置静态初值。按钮动作在窗口构造时绑定 |
| `component("wave"_id, [] { return Waveform{}; })` | 由工厂在挂载时原位构造一个独立组件，按返回值推导类型。允许组件没有默认构造函数、禁止复制和移动，位置 ID 由布局提供 |
| `pageBook("book"_id).pages(...)` | 根据页面、分组和顺序生成页簿，自动装配导航 |
| `label("status"_id, "等待").borrow(state)` | 从左值推导借用对象的类型及只读性，见[第 9.4 节](#resources) |

**【约定】**

- `"name"_id` 逐层匹配直接子项。静态兄弟 ID 唯一，跨分支可重名。重复、缺失或非法路径给出编译期诊断。动态行按业务键定位。
- `margin`、`spacing`、`padding` 返回新的描述值，重复赋值取最后一次。`-1.f` 取主题值，`0.f` 显式清零。`children` 或 `child` 完成本节点描述。相同类型的子项按下标配对。
- 每个直接内容项只在创建时消费一次描述。临时描述可直接传入，具名描述可用 `std::move` 移交。显示、调整大小、更新状态和切换宿主时保留原树、成员视图、输入缓冲与订阅。
- 业务可以把构造中的绑定逻辑拆成普通函数。控件路径由视图持有，模型不导入 MKUI。控制器负责把视图动作连接到业务命令。需要校验、撤销的输入先写编辑缓冲，再由业务明确提交。
- 进入布局的节点应当产生内容或改变子项的测量、裁剪、布局或绘制。计时、轮询和模型更新通过调度器执行，避免空节点额外占用一段行距。测量函数只读相同输入并产生稳定结果。

### 4.2 页面自动装配

页簿描述用 `page` 声明页面 ID、标题和内容，用 `pageGroup` 组合分组。每个逻辑窗口各自拥有页面实例和选中状态。共用外框可提取成返回布局描述的函数，自绘页可将实现 `draw(const Rect&)` 的组件作为页面内容。

~~~cpp
namespace GalleryUI {
    auto layout() {
        using namespace Mk::ui;
        return pageBook("book"_id).pages(
            page("intro"_id, "首页", label("welcome"_id, "欢迎")),
            pageGroup("tools"_id, "工具").pages(
                page("settings"_id, "设置", label("summary"_id, "设置内容"))
            )
        );
    }

    using View = decltype(layout())::View;
}

struct Gallery {
    GalleryUI::View window;

    explicit Gallery(Mk::window& w)
        : window(w.mountLayout(GalleryUI::layout())) {}
};
~~~

**【设计】** 页面装配是框架组件的明确职责。应用不需要编写页面注册函数。挂载完成时按目录顺序展开叶子，生成导航、选择映射和绘制回调，外框在内容就位后完成绑定。当前选择越界时调整至有效范围，空目录显示空页。动态页面增删经同一挂载事务更新映射。显示页只绘制当前内容，其余页保留自身状态。隐藏再显示不重复注册。卸载时先断开页面回调和订阅，再解除借用。

<a id="mount-layout"></a>

### 4.3 用 mountLayout 创建内容并保存视图

**【设计】** 每次 `w.mountLayout(description)` 创建一个直接内容项并返回该项的强类型视图。一个视图只以一个根为起点。要让 `window[]` 访问多个区域，可以把它们组合到同一棵树里。需要独立排列或替换的根分别挂载、分别保存视图，各视图共享逻辑窗口。

<a id="mount-widget"></a>

#### 直接挂载普通控件

窗口自身具备布局能力。下面三个控件按成员声明顺序直接纵向排列。单个控件已经是根，用 `root()` 取得它，后续成员函数仍能更新它。

~~~cpp
namespace TrainingUI {
    using namespace Mk::ui;

    auto title() { return label("title"_id, "模型训练"); }
    auto start() { return button("start"_id, "开始"); }
    auto stop()  { return button("stop"_id, "停止"); }

    using TitleView = decltype(title())::View;
    using StartView = decltype(start())::View;
    using StopView  = decltype(stop())::View;
}

struct TrainingPanel {
    TrainingUI::TitleView title;
    TrainingUI::StartView start;
    TrainingUI::StopView stop;

    explicit TrainingPanel(Mk::window& w)
        : title(w.mountLayout(TrainingUI::title())),
          start(w.mountLayout(TrainingUI::start())),
          stop(w.mountLayout(TrainingUI::stop())) {
        start.root().onClick([this] { setRunning(true); });
        stop.root().onClick([this] { setRunning(false); });
        setRunning(false);
    }

    void setRunning(bool running) {
        title.root().text = running ? "正在训练" : "模型训练";
        start.root().enabled = !running;
        stop.root().enabled = running;
    }
};
~~~

#### 同一窗口混排布局和控件

工具栏、内容区和状态标签有各自的视图。工具栏是本例的主布局，成员命名为 `window`。`window.setLayout(...)` 和 `window.setPadding(...)` 作用于整个逻辑窗口。`window["save"_id]` 只在工具栏内定位按钮。

~~~cpp
namespace EditorUI {
    using namespace Mk::ui;

    auto layout() {
        return row("toolbar"_id).children(button("save"_id, "保存"));
    }

    auto content() {
        return column("content"_id).children(label("name"_id, "项目一"));
    }

    auto status() { return label("status"_id, "就绪"); }

    using View = decltype(layout())::View;
    using ContentView = decltype(content())::View;
    using StatusView = decltype(status())::View;
}

struct EditorPanel {
    EditorUI::View window;
    EditorUI::ContentView content;
    EditorUI::StatusView status;

    explicit EditorPanel(Mk::window& w)
        : window(w.mountLayout(EditorUI::layout())),
          content(w.mountLayout(EditorUI::content())),
          status(w.mountLayout(EditorUI::status())) {
        using namespace Mk::ui;
        window.setLayout(ColumnLayout{.spacing = 8.0f});
        window.setPadding(Insets{16, 12, 16, 12});
        window["save"_id].onClick([this] {
            status.root().text = "已请求保存";
        });
    }

    void rename(std::string name) {
        using namespace Mk::ui;
        content["name"_id].text = std::move(name);
    }
};
~~~

#### 更换内容时如何更新视图

**【约定】** `slot()` 标识位置，`View` 标识这一位置上的特定内容。原位替换返回新视图。新旧类型相同时可直接赋给原成员，类型发生变化时用新描述对应的视图接收。旧视图及其副本随旧内容失效。完整规则见[第 9.2 节](#layout-changes)。

~~~cpp
namespace PreviewUI {
    auto layout(std::string name = "预览") {
        using namespace Mk::ui;
        return row("preview"_id).children(
            label("name"_id, std::move(name)),
            button("close"_id, "关闭")
        );
    }

    using View = decltype(layout())::View;
}

struct PreviewPanel {
    PreviewUI::View window;

    explicit PreviewPanel(Mk::window& w)
        : window(w.mountLayout(PreviewUI::layout())) {
        bind();
    }

    void replacePreview(std::string name) {
        if (!window.valid()) return;
        auto slot = window.slot();
        window = window.replaceLayout(slot, PreviewUI::layout(std::move(name)));
        bind();
    }

    void bind() {
        using namespace Mk::ui;
        window["close"_id].onClick([this] {
            window.removeLayout(window.slot());
        });
    }
};
~~~

上例替换整个内容项。如果只修改名称，直接写 `window["name"_id].text` 即可，原按钮和事件绑定都会保留。点击「关闭」仅移除预览项。若希望关闭整个窗口，可在该按钮回调中直接调用 `window.requestClose()`。

| 目的 | 写法 |
|---|---|
| 初始化主视图成员 | `window(w.mountLayout(CounterUI::layout()))` |
| 访问一个直接子项 | `window["title"_id]` |
| 操作单独挂载的按钮 | `start.root().onClick(fn)` |
| 保存位置 | `auto slot = content.slot()` |
| 用相同类型的布局替换 | `content = window.replaceLayout(slot, nextLayout())` |
| 移除并由逻辑窗口回收 | `window.removeLayout(slot)` |
| 创建有自己业务实例的内嵌子窗口 | `app.createChild<Inspector>("属性", Mk::Embedded::right(320))` |

<a id="modular-ui"></a>

### 4.4 一个窗口分模块编写 UI

**【设计】** 按用户能辨认的功能区域拆文件。例如，计数器分成「标题与数值」和「操作按钮」两个区域。每个区域描述自己的布局，绑定自己的控件。上层决定区域放在哪里。业务只把组合后的描述交给逻辑窗口一次，将视图保存为成员，再向各区域分发子树引用。

**拆文件本身不增加 UI 节点。** 例如把第 2 节的 `row("buttons"_id)` 整段提取成函数，父级用该函数的返回值替换原表达式，`buttons/add` 路径和间距都保持原样。要让一组控件独立控制排列、边距或显隐时，再为它们引入布局容器。

| 要解决的问题 | 选择 | 谁管理实例 |
|---|---|---|
| 一排工具按钮需要单独维护 | 提取区域模块，向父布局返回 `layout()` | 真实按钮随父布局一起构造 |
| 多个页面复用带编辑状态和绘制逻辑的波形控件 | 布局中写 `component("wave"_id, [] { return Waveform{}; })` | 每个出现位置各有一个组件实例 |
| 检查器需要独立关闭、浮动或重新停靠 | 通过父窗口句柄调用 `createChild<Inspector>(...)` | 引擎管理独立业务窗口，见[第 3 节](#workspace) |

#### 模块职责与调用顺序

**【约定】** 区域使用独立命名空间，例如 `CounterHeader` 和 `CounterButtons`。下列函数由业务代码显式调用，框架不按名称查找或自动调用它们。

| 位置 | 接口 | 责任 |
|---|---|---|
| 区域模块 | `layout()` | 按值返回 Builder 描述，只设置控件、ID、初值和局部几何 |
| 区域模块 | `bind(auto& area, Controller& controller)` | 接收实际子树，连接输入或更新显示。纯静态区域可省略 |
| 组合模块 | `layout()`、`using View = decltype(layout())::View;` | 组合全部区域，公开整棵布局对应的视图类型 |
| 组合模块 | `bind(View& window, Controller& controller)` | 用 `window[]` 取得各区域的直接根，分别传给区域模块 |
| 业务窗口 | `CounterUI::View window;` | 声明视图成员，在初始化列表中写 `window(w.mountLayout(CounterUI::layout()))`。整棵树只挂载一次 |
| 业务窗口构造函数体 | `CounterUI::bind(window, controller)` | 连接各区域，全部绑定后用模型当前值刷新一次 |
| 控制器与模型 | 业务动作、`refresh()` | 模型持有状态和业务规则。控制器执行命令并通知视图。控件路径与文本格式化留在区域内 |

#### 文件边界与所有权

1. **整窗视图与区域引用分开。** 组合模块导出 `layout()`、`View` 和 `bind(View& window, ...)`。嵌套区域导出 `layout()` 和按需提供的 `bind(auto& area, ...)`，可以继续访问自己的子项。模块接口须提供推导返回类型和泛型绑定所需的定义。
2. **每层只认识自己的直接子项。** 组合模块知道 `header`、`buttons`。按钮模块只知道 `add`、`sub`、`reset`。移动按钮区域时，修改负责移动它的父布局和对应的 `bind` 路径即可。各区域不导入兄弟区域、上层组合模块或窗口类。
3. **每个按钮只绑定一次。** 多个按钮可以调用同一条业务命令。控制器以业务值通知显示区域，按钮无需知道数值标签在哪个文件。显示、隐藏、调整大小和重绘均沿用已有绑定。刷新只修改变化的属性。
4. **状态按窗口实例持有。** 同一窗口内，回调可以借用地址稳定且在回调期间存活的成员。禁止捕获临时 Builder、短命局部变量，或把借用引用交给后台任务。跨窗口和跨线程按[第 10 节](#messages)投递值消息。
5. **按实际寿命管理资源。** 区域随所属根释放。回调的持有者可能活得更久时，通过 `weak()` 访问目标，外部订阅用 RAII 令牌管理。窗口关闭顺序见[第 9 节](#lifetime)。

<a id="modular-counter"></a>

### 4.5 分模块计数器完整示例

[仓库示例](../examples/modular_counter/counter_ui.cppm)使用相同的六个模块和一个入口。源码工程的目标名为 `mkui_modular_counter`，独立使用 SDK 构建 `examples` 时目标名为 `modular_counter`。两个目标共用[源文件清单](../examples/targets.cmake)。

下面是一份独立消费工程的全部文件。它沿用[第 2 节](#counter)的业务规则，把标题和数值放入可独立设置间距的 `header` 列，操作行命名为 `buttons`。整个窗口只有一个直接挂载项 `root`。

~~~text
counter/                         窗口中的控件树
├── CMakeLists.txt               root · column
├── main.cpp                     ├── header · column
├── counter_window.cppm          │   ├── title · label
├── counter_ui.cppm              │   └── value · label
├── counter_model.cppm           └── buttons · row
├── counter_controller.cppm          ├── add · button
└── ui/                              ├── sub · button
    ├── header.cppm                  └── reset · button
    └── buttons.cppm
~~~

#### 1. `counter_model.cppm` · 保存状态与业务规则

~~~cpp
export module counter.model;
import std;

export class CounterModel {
public:
    [[nodiscard]] std::int64_t value() const { return count; }

    void add() {
        if (count < std::numeric_limits<std::int64_t>::max()) ++count;
    }

    void sub() {
        if (count > std::numeric_limits<std::int64_t>::min()) --count;
    }

    void reset() { count = 0; }

private:
    std::int64_t count{};
};
~~~

#### 2. `counter_controller.cppm` · 执行动作并通知显示区域

控制器借用本窗模型。这个例子只有一个数值显示区域，`setOnValue` 设置一个回调，重复设置会替换前一个。需要多个独立订阅者时，按[第 10 节](#messages)使用本窗事件总线。

~~~cpp
export module counter.controller;
import std;
import counter.model;

export class CounterController {
public:
    explicit CounterController(CounterModel& source) : model(source) {}

    void setOnValue(std::function<void(std::int64_t)> callback) {
        onValue = std::move(callback);
    }

    void refresh() const {
        if (onValue) onValue(model.value());
    }

    void add() {
        model.add();
        refresh();
    }

    void sub() {
        model.sub();
        refresh();
    }

    void reset() {
        model.reset();
        refresh();
    }

private:
    CounterModel& model;
    std::function<void(std::int64_t)> onValue;
};
~~~

#### 3. `ui/header.cppm` · 标题与数值

这个模块决定数值显示在哪里、怎样格式化。`bind` 得到的 `area` 就是 `header`，访问数值只需走一层。

~~~cpp
export module counter.header;
import std;
import mkui;
import counter.controller;

export namespace CounterHeader {
    auto layout() {
        using namespace Mk::ui;
        return column("header"_id)
            .margin(0)
            .spacing(8)
            .children(
                label("title"_id, "计数器"),
                label("value"_id, "0")
            );
    }

    void bind(auto& area, CounterController& controller) {
        using namespace Mk::ui;
        controller.setOnValue([target = area["value"_id].weak()](std::int64_t value) {
            if (auto* display = target.get()) {
                display->text = std::to_string(value);
            }
        });
    }
}
~~~

#### 4. `ui/buttons.cppm` · 操作按钮

三个按钮分别连接到控制器的三个动作。它们只需要本行的局部 ID。

~~~cpp
export module counter.buttons;
import std;
import mkui;
import counter.controller;

export namespace CounterButtons {
    auto layout() {
        using namespace Mk::ui;
        return row("buttons"_id)
            .margin(0)
            .spacing(8)
            .children(
                button("add"_id,   "增加"),
                button("sub"_id,   "减少"),
                button("reset"_id, "重置")
            );
    }

    void bind(auto& area, CounterController& controller) {
        using namespace Mk::ui;
        area["add"_id].onClick([&controller] { controller.add(); });
        area["sub"_id].onClick([&controller] { controller.sub(); });
        area["reset"_id].onClick([&controller] { controller.reset(); });
    }
}
~~~

#### 5. `counter_ui.cppm` · 组合布局并分发子树引用

`layout()` 自下而上拼出描述。`View` 表示从整个计数器根开始访问的类型。`bind()` 通过视图拿到两个区域的引用，各自只需处理本区域内的路径。

~~~cpp
export module counter.ui;
import std;
import mkui;
import counter.controller;
import counter.header;
import counter.buttons;

export namespace CounterUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id)
            .margin(20)
            .spacing(12)
            .children(
                CounterHeader::layout(),
                CounterButtons::layout()
            );
    }

    using View = decltype(layout())::View;

    void bind(View& window, CounterController& controller) {
        using namespace Mk::ui;
        CounterHeader::bind(window["header"_id], controller);
        CounterButtons::bind(window["buttons"_id], controller);
    }
}
~~~

#### 6. `counter_window.cppm` · 保存视图并连接业务

成员按 `model`、`controller`、`window` 的声明顺序初始化。`window` 就位后，构造函数体执行绑定和首次刷新。后续成员函数仍可使用它。`setActionsEnabled` 只访问组合层公开的按钮区域，具体按钮由区域内部管理。

~~~cpp
export module counter.window;
import std;
import mkui;
import counter.model;
import counter.controller;
import counter.ui;

export class CounterWindow {
public:
    explicit CounterWindow(Mk::window& w)
        : controller(model),
          window(w.mountLayout(CounterUI::layout())) {
        CounterUI::bind(window, controller);
        controller.refresh();
    }

    void setActionsEnabled(bool enabled) {
        using namespace Mk::ui;
        window["buttons"_id].enabled = enabled;
    }

    CounterWindow(const CounterWindow&) = delete;
    CounterWindow& operator=(const CounterWindow&) = delete;
    CounterWindow(CounterWindow&&) = delete;
    CounterWindow& operator=(CounterWindow&&) = delete;

private:
    CounterModel model;
    CounterController controller;
    CounterUI::View window;
};
~~~

#### 7. `main.cpp` · 创建窗口并进入主循环

~~~cpp
import std;
import mkui;
import counter.window;

int main() {
    auto& en = Mk::engine();
    auto counter = en.create<CounterWindow>("计数器");
    counter.show();
    return en.run();
}
~~~

#### 8. `CMakeLists.txt` · 把六个模块和一个入口编入同一目标

沿用[第 14 节](#engineering)的 Windows x64、MSVC 和静态运行库约定，使用 Ninja 和支持 `import std;` 的工具链。构建环境提供已安装的 mkui 包及其依赖。

~~~cmake
cmake_minimum_required(VERSION 4.5)
project(counter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_package(mkui CONFIG REQUIRED)

add_executable(counter main.cpp)
target_sources(counter PRIVATE
    FILE_SET modules TYPE CXX_MODULES FILES
        counter_model.cppm
        counter_controller.cppm
        ui/header.cppm
        ui/buttons.cppm
        counter_ui.cppm
        counter_window.cppm
)
set_target_properties(counter PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_compile_options(counter PRIVATE /utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
target_link_libraries(counter PRIVATE Mk::mkui)
~~~

#### 从点击到显示

第一次 `refresh()` 读取模型当前值，因此即使将来改为从文件恢复计数，首次显示也以模型为准。点击「增加」后，调用关系如下。

~~~text
buttons/add 的点击回调
    → CounterController::add()
        → CounterModel::add()           修改本窗数值
        → CounterController::refresh()  读出最新值
            → CounterHeader 注册的回调
                → header/value.text     写入格式化文本
~~~

按钮的回调借用本窗控制器。控制器保存的显示回调只持有数值标签的弱引用，调用时才取得当前节点。两条连接都不会延长对方寿命。构造期的首次刷新可以访问本窗刚创建的节点。关闭时引擎停止派发，逻辑窗口使视图和弱引用失效、解绑并释放整棵树，随后业务实例依次析构 `window`、`controller` 和 `model`。视图析构只释放自身的借用记录。这个例子无需额外的销毁函数。

<a id="modular-workbench"></a>

### 4.6 大型工作台怎样继续拆分

**【约定】** 先按业务窗口分目录，再按窗口内的功能区域分模块。以下示意中，侧栏、工作区和属性栏固定在主窗口内，训练和设置各有独立的业务窗口。

~~~text
gui/
├── main.cpp                         创建窗口、连接动作和消息端点
├── app/
│   ├── app_window.cppm              持有模型、控制器和主视图，连接业务
│   ├── app_model.cppm               工作台状态与业务规则
│   ├── app_controller.cppm          打开项目、保存、开始训练等动作
│   ├── app_ui.cppm                  组合整窗布局，分发子树引用
│   ├── ui/
│   │   ├── titlebar.cppm
│   │   ├── menubar.cppm
│   │   ├── toolbar.cppm
│   │   ├── sidebar.cppm
│   │   ├── workspace.cppm
│   │   ├── inspector.cppm
│   │   └── statusbar.cppm
│   └── components/                  工作台内复用的有状态组件
│       ├── audio_player.cppm
│       ├── waveform.cppm
│       └── task_list.cppm
├── training/                        训练窗口及其区域
├── settings/                        设置窗口及其区域
└── messages/
    └── messages.cppm                跨窗共享的值消息类型
~~~

下面节选 `app_ui.cppm` 的组合部分。各区域沿用[计数器](#modular-counter)的接口，区域根 ID 与文件名对应。外层列控制纵向顺序，中间的 `body` 行负责横向排列三个区域。

~~~cpp
export namespace AppUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id)
            .margin(0)
            .spacing(0)
            .children(
                TitleBar::layout(),
                MenuBar::layout(),
                ToolBar::layout(),
                row("body"_id)
                    .margin(0)
                    .spacing(8)
                    .children(
                        SideBar::layout(),
                        Workspace::layout(),
                        Inspector::layout()
                    ),
                StatusBar::layout()
            );
    }

    using View = decltype(layout())::View;

    void bind(View& window, AppController& controller) {
        using namespace Mk::ui;
        TitleBar::bind(window["titlebar"_id], controller);
        MenuBar::bind(window["menubar"_id], controller);
        ToolBar::bind(window["toolbar"_id], controller);

        auto& body = window["body"_id];
        SideBar::bind(body["sidebar"_id], controller);
        Workspace::bind(body["workspace"_id], controller);
        Inspector::bind(body["inspector"_id], controller);

        StatusBar::bind(window["statusbar"_id], controller);
    }
}
~~~

七个区域共用一次挂载。下面是 `App` 的成员节选，业务收到命令时可以直接切换整个侧栏的显隐。

~~~cpp
AppModel model;
AppController controller;
AppUI::View window;

explicit App(Mk::window& w)
    : controller(model),
      window(w.mountLayout(AppUI::layout())) {
    AppUI::bind(window, controller);
    controller.refresh();
}

void showSidebar(bool visible) {
    using namespace Mk::ui;
    window["body"_id]["sidebar"_id].visible = visible;
}
~~~

| 后续变化 | 修改位置 |
|---|---|
| 工具栏和菜单都需要「保存」 | 两个区域分别把动作接到同一个 `controller.save()`，保存逻辑只写一份 |
| 工作区继续拆成时间线、轨道和播放器 | 让 `Workspace::layout()` 和 `Workspace::bind()` 再组合下一层。保持 `workspace` 根 ID，`AppUI` 和窗口类无需了解内部路径 |
| 把固定属性栏改为可浮动面板 | 从 `body` 的布局和绑定中移除该区域。新业务窗口复用区域布局，由入口按[第 3 节](#workspace)创建子窗口并连接消息。同一个面板只在一处持有和挂载 |
| 控制器的职责过多 | 按项目操作、播放、训练等业务拆分。由上层向各区域传入所需的控制器或动作，避免让区域依赖整个窗口 |

<a id="api"></a>

## 5. API 与使用约定

**【设计】** 表中 `w` 是构造参数 `Mk::window&`，`window` 是业务类保存的强类型 `View`，`handle` 是引擎颁发的 `WindowHandle<T>`。视图将内容访问定位到绑定的根，将窗口管理、布局管理、事件和调度操作转发给所属逻辑窗口。

| 调用 | 约定 |
|---|---|
| `Mk::engine()` | 在 UI 主线程首次获取，单进程单引擎 |
| `en.create<T>(title)` | 创建独立顶层窗口，完成构造和挂载后返回类型化弱句柄 |
| `handle.createChild<U>(title, placement)` | 在有效父实例下创建子窗口。位置必须指定内嵌或浮动，空父句柄创建失败 |
| `en.find<T>(id)`、`handle.get()` | 当前 UI 调用内借用业务对象。不存在、关闭中、代次或类型错误返回空 |
| `handle.id()`、`window.id()` | 取得同一实例 ID。构造期间已预留，发布后才能通过注册表查到 |
| `window.parentId()`、`childrenIds()`、`rootId()`、`isRoot()` | 查询直接父窗口、直接子窗口 ID 快照、顶层祖先、是否顶层。独立顶层窗口父 ID 为空 |
| `show()`、`hide()`、`requestClose()` | 句柄、逻辑窗口和有效视图都可以操作所属窗口。关闭请求经关闭决策处理，失效句柄无副作用 |
| `window.setTitle(text)` | 更新逻辑标题，浮动时同步原生标题，内嵌时更新面板标题。身份和持久化键不变 |
| `handle.floatOut()`、`handle.dock(placement)` | 请求更换子窗口的承载方式，在安全边界提交，见[第 8 节](#docking) |
| `w.mountLayout(description)` | 由逻辑窗口独占根，按登记顺序排列。按值返回描述对应的 `View`，直接初始化业务成员。[查看示例](#mount-layout) |
| `w.mountLayout(description, placement)` | 创建时指定位置和几何约束，返回同类型的视图 |
| `window["id"_id]`、`window.root()` | 分别返回直接子项和根本身的强类型引用。多级访问逐层使用 `[]` |
| `window.valid()`、`window.slot()` | 前者检查本次挂载是否仍有效，后者取得直接内容项的位置句柄。嵌套子项由容器管理 |
| `button.onClick(fn)` | 设置按钮的主处理函数，再次设置替换原处理函数 |
| `node.weak()`、`weak.get()` | 保存单个节点的弱引用。在 UI 线程取得本次调用可借用的指针，目标失效时返回空 |
| `window.replaceLayout(slot, description)` | 在原位置构造新内容，按值返回新描述对应的 `View`。位置保持，旧视图失效 |
| `window.removeLayout(slot)` | 撤销内容和位置，逻辑窗口在安全边界解绑并回收 |
| `window.setPlacement(slot, placement)` | 改变几何约束，保留视图、内容身份、位置句柄和顺序 |
| `window.setLayout(strategy)`、`setPadding(insets)`、`contentRect()` | 选择内容布局、更新边距、取得已完成布局的内容矩形 |
| `window.events()` | 本逻辑窗口的同步事件总线。订阅令牌由订阅者保存 |
| `handle.endpoint<M>()` | 在 UI 线程生成 `Sender<M>`。接收窗口须支持 `onMessage(M)` |
| `window.setFrameLimit(hz)`、`window.requestFrame()` | 设置更新上限或请求一次更新。内嵌窗口把呈现工作交给宿主 |
| `en.run()`、`en.quit()` | 运行唯一主循环，或发起有序退出。禁止嵌套运行 |

**【约定】** 创建窗口、查找、操作控件、订阅、切换模式和解除挂载都在 UI 线程执行。可跨线程复制和投递 `Sender<M>`。可传递 ID 值，但后台不得据此查询 UI。不得依赖全局“当前窗口”。强类型视图只在 UI 线程使用，不得传给工作线程。窗口弱句柄可长期保存，`get()` 返回的对象指针只能在当前 UI 调用中借用。进入另一回调或帧后重新查找。

**【边界】** 创建失败抛出带阶段信息的异常，非法父关系用 `std::invalid_argument`，原生初始化失败用 `std::runtime_error`。新窗口初始隐藏。应用完成接线后调用 `show()`。通过 `window.onShow(fn)`、`onHide(fn)`、`onResize(fn)`、`onCloseRequest(fn)` 显式登记业务回调。框架按实际状态变化通知，重复请求相同状态不产生重复事件。创建失败不得对外发布句柄。

<a id="tree"></a>

## 6. 统一 UI 树与数据结构

### 6.1 所有权与层级

**【设计】** 引擎是逻辑根。每个已挂载节点恰有一个父节点。窗口可以持有多个布局、单个控件和多个子窗口。直系子窗口的逻辑父节点固定为创建它的窗口。浮动、停靠、页签合并和调整分隔条只改变呈现位置。

| 访问起点 | 子节点来源 | 对象的拥有者 |
|---|---|---|
| Engine | 已发布的顶层窗口 | 注册槽中的独占窗口实例 |
| 逻辑窗口 | 窗口创建的直接内容项及子窗口的从属记录 | 逻辑窗口独占各个控件根，子窗口实例由引擎拥有 |
| 静态容器 | 按声明顺序内嵌的子项或单个内容项 | 父容器，随所属根一起释放 |
| 动态容器 | 本容器有效槽位及顺序链接 | 动态容器的稳定对象存储 |
| 复合组件 | 一次访问协议公开的内容节点 | 组件实例 |

注册表只保存身份、代次、可访问状态和窗口实例所有权。父窗口的挂载记录与子节点的反向关联组成一条逻辑边。引擎不再维护一份平行的父子窗口表。原生平台关系、停靠分割信息和绘制快照从这棵树生成，不参与业务对象所有权。

**【约定】** 检查器使用的通用节点视图按 `Engine`、`Window`、`Layout`、`Widget` 区分节点种类。`node.parent()` 取得直接父节点，`node.window()` 取得包含自身在内最近的逻辑窗口，`node.rootWindow()` 取得顶层窗口祖先，`node.visitChildren(visitor)` 只枚举直接子项。没有对应节点或节点已解绑时，查询返回空视图。以工作台的 `play` 按钮为例，直接父节点为 `timeline`，所属窗口为 `Editor`，顶层为 `App`。拖出后改变的是原生宿主，三项查询结果都保持不变。

这种通用视图用于遍历和查询。业务持有的 `View` 由具体布局推导，可在成员函数中进行静态路径访问。

每种组件只有一条子节点枚举路径。自定义 `visitChildren(visitor)` 一次交出每个直接子项。普通元组、单子项和页面内容由对应组件的访问实现处理。不能同时沿页面外框和页面目录再次访问同一内容对象。

### 6.2 静态对象、动态索引和窗口身份

**【设计】** 每个直接内容项在逻辑窗口中有一个稳定的根对象。逻辑窗口独占根的存储，记录其位置、内容代次和按具体类型生成的访问与销毁操作。`View` 是轻量的非拥有对象，不创建额外 UI 节点，也不复制根或子控件。

~~~text
引擎持有的窗口实例
├── 逻辑窗口 w
│   └── 内容槽 → 唯一的根 → buttons → add
└── 业务对象 Counter
    ├── model
    └── CounterUI::View window
        ├── 窗口操作 → w
        └── 静态路径 → 上述根
~~~

**【约定】** 视图类型由描述中的实际根类型决定，框架内部按根类型实现下标运算。视图保存所属逻辑窗口的非拥有身份及带代次的内容定位信息。首次进入根时先验证目标，再按编译期下标访问静态子项并保留引用类型。每条路径无须遍历控件树。兄弟窗口即使布局类型相同，也通过不同的窗口身份和内容记录定位。

静态子项内嵌在根及各级容器中。槽表扩容或重排只移动索引和所有权记录，根地址保持稳定。统一管理不同类型的根无需为每个静态子项单独分配通用节点。下面的字段只表示数据责任。

~~~cpp
struct WindowId {
    std::uint32_t slot;
    std::uint64_t generation;
};

struct NodeId {
    std::uint32_t index;
    std::uint32_t generation;
};

struct NodeLink {
    std::uint32_t parent;
    std::uint32_t firstChild;
    std::uint32_t nextSibling;
    std::uint32_t prevSibling;
};

struct DynamicStorage {
    std::vector<NodeLink> links;
    std::vector<std::uint32_t> generations;
    std::vector<std::uint32_t> freeSlots;
};
~~~

- `WindowId` 全引擎有效，`NodeId` 只在所属动态存储内有效。跨容器定位要带所属窗口、容器身份与节点代次。平台窗口 ID、控件路径、业务主键和持久化键各有作用域，禁止相互代用。
- 链接数组保存拓扑，动态控件本体放在地址稳定的存储中。四个 32 位索引的字段合计 16 字节，仅计算链接载荷。哨兵索引表示空链接。释放时先撤销有效性，再增加代次，才允许复用。代次耗尽的槽退出复用。
- 静态路径由编译期下标展开。动态节点在已知槽位下校验、查父和移动到下一兄弟为 O(1)。已知相邻位置时断链和插入为 O(1)，不含分配与扩容。枚举 k 个子节点为 O(k)，卸载 n 个节点为 O(n)。
- 挂载后禁止移动捕获自身地址的业务对象。业务对象可长期保存强类型成员视图，检查器取得的通用节点视图仅供短期只读访问。检查器在 UI 线程遍历并生成独立快照，异步消费者只接收值数据。

### 6.3 遍历范围和内存

**【约定】** 结构检查可从引擎走到所有节点。挂载与解绑按逻辑窗口分段，各窗口只处理自己的内容项。布局遇到内嵌窗口时分配矩形并进入其局部布局，遇到浮动子窗口时跳过，由对应宿主独立生成帧。关闭遍历涵盖全部后代窗口，包括隐藏和浮动的窗口。

**【设计】** 高频数据保存可见性、交互状态、尺寸提示、已分配矩形、脏位和版本。对齐覆盖、额外样式、动态可见性谓词和几何缓存按需创建。父关系使用轻量的非拥有链接，记录父节点时不申请整块低频数据。进入逻辑窗口时确定所属窗口 ID，进入浮动窗口时同时切换原生宿主。禁止用无类型父地址强转取窗口。

**【边界】** 直接挂载项按稳定槽和代次验证，绘制顺序使用可复用的连续索引序列。未发生结构变化时复用顺序。回调移除节点使本帧记录立即失效，实际回收推迟到没有读者时。禁止绘制每项前从头扫描所有挂载项。

<a id="layout"></a>

## 7. 窗口布局与输入

### 7.1 从窗口内容区到实际命中矩形

布局使用逻辑单位和局部坐标。父容器将矩形交给子项，子项只在自己的区域内布局。以下规则同时适用于顶层窗口、浮动窗口和内嵌窗口的内容。

1. **扣边距。** 窗口四边留白只扣一次，得到 `contentRect()`。布局容器再扣自己的留白。负跨度按零处理。绘制过程中移动光标不会改写本次内容区。
2. **测量。** 读取当前字号、主题、可用空间、内容和尺寸覆盖。固定尺寸优先，随后是首选值或自然尺寸，再应用最小和最大范围。`Em` 单位按实际字号换算。无效范围须在赋值时报告。
3. **分配。** 隐藏项退出布局，禁用但可见的项保留位置。相邻可见项之间只加一次间距。单个可见项获得整个可用区域，再应用尺寸和对齐。先安排停靠区域，再为中央内容执行局部布局。
4. **裁剪。** 逐层与父裁剪矩形求交。绘制和命中共用可见矩形。面积为零时跳过可见内容提交，同时妥善终止失效的悬停和捕获。显式固定或填充的按钮轴决定实际点击范围。
5. **保留身份。** 修改布局策略、改变边距、移动分隔条或移除前面的兄弟节点，都不改变仍挂载控件的身份、编辑缓冲与焦点。

| 策略 | 主规则 | 边界行为 |
|---|---|---|
| `ColumnLayout` | 默认纵排。主轴按尺寸、间距和伸缩权重分配 | 交叉轴支持起端、居中、末端、填充 |
| `RowLayout` | 横排，与纵排共用同一求解器 | 剩余空间按伸缩权重分配，达到上限后在仍有容量的项中重新分配 |
| `OverlayLayout` | 同一区域内按登记顺序从底到顶绘制 | 上层先接收新按下事件。显式指针穿透的装饰项不抢输入 |
| `AnchorLayout` | 水平和垂直各解一个轴 | 单边锚定、居中、双边跨度都相对当前内容区 |

**【约定】** `Axis::start(d)` 从起端留 d，`end(d)` 从末端留 d，`center()` 居中，`between(a,b)` 使用扣除两端后的跨度。固定或最大尺寸造成留白时按轴对齐。普通自然尺寸按钮拿到富余空间时不扩大点击范围。显式 `120 × 36` 按钮的文字外留白同样可点击。

#### 空间不足时的分配

普通矩形布局在每层用分配范围裁剪绘制和新按下命中。零宽或零高释放失效输入，不提交正文。独立弹窗、菜单栏和工具提示拥有自己的绘制区域。菜单内的流式控件继续按原生自然大小提交。

`Mk::wg2::setShrinkPriority(child, priority)` 只影响当前行或列的主轴。数值大的组先缩，组内按可缩容量同比例收缩，默认值为 0。`setStretch` 只决定增加空间时的分配。最小尺寸和不可收缩项仍放不下时，`row.mainAxisDeficit()` 或 `column.mainAxisDeficit()` 返回最近一次求解的缺口，包含间距和边距。容器裁剪越界内容，应用根据需要选择滚动、精简或重排。

~~~cpp
using namespace Mk::wg2;
setSizeOverrides(wave, {.minHEm = 1.5f, .prefHEm = 7.f, .shrinkPriority = 1});
auto split = responsiveSplit(bounds, list, detail, {
    .gap = 12, .firstFraction = .56f, .firstStackedFraction = .48f,
    .firstMinimum = {320, 120}, .secondMinimum = {280, 180}});
layout(list, split.first);
layout(detail, split.second);
~~~

两栏最小宽度与间距之和等于可用宽度时仍横排。`firstHint`、`secondHint` 是按实际分配宽度取得的测量结果，`deficit` 给出无法满足的下限。函数只测量与分配，应用可以独立判断详情密度，继续绘制同一对子项。测量回调应无副作用。

#### 按分栏实际宽度选择详情密度

`Preferred` 默认允许沿主轴收缩到 0，`hint` 表示自然尺寸。若外层纵排压低操作行，内层横排的按钮也会变矮，`mainAxisDeficit() == 0` 只说明可缩容量足够。对必须保留高度的操作行明确指定 `minHEm`、`fixedH` 或不可缩策略。所有硬下限仍放不下时，应用需选择滚动或精简内容。

`responsiveSplit` 先定方向和矩形。它返回的 `secondHint` 反映调用时的显隐和尺寸。此后要比较其他密度，可使用 `LayoutCandidate` 在同一个分配宽度上试算。下面假设 `info`、`wave` 位于 `detail` 的内容列 `fields` 中。

~~~cpp
using namespace Mk::wg2;
auto split = responsiveSplit(bounds, list, detail, options);
LayoutCandidate full, compact;
full.setVisible(info, true);
full.setLength(fields.spacing, 12);
full.setSizeOverrides(wave, {.fixedHEm = 7});
compact.setVisible(info, false);
compact.setLength(fields.spacing, 6);
compact.setSizeOverrides(wave, {.minHEm = 1.5f, .prefHEm = 4, .shrinkPriority = 1});

const auto needed = full.measureAtWidth(detail, split.second.w);
(needed.h <= split.second.h ? full : compact).apply();
layout(list, split.first);
layout(detail, split.second);
~~~

- `measureAtWidth(widget, width)` 返回当前内容的自然 `Size`。宽度须为非负有限值，传入真实分配宽度。测量卡片会包含卡片内外边距。子控件尺寸覆盖由其父容器计算，根本身的外部轨道约束仍由调用它的父级处理。
- 方案保存节点、属性的借用地址。先完成挂载，再建立方案。静态树可重复使用方案，移动、替换或卸载节点前应丢弃对应方案。显隐有 `visibleFn` 控制的节点不能再由方案控制显隐。
- `setLength` 支持 `Property<float, Dirty::MeasureLayout>`，例如容器的间距、边距和卡片内边距。每个候选都应明确写出随密度变化的字段，省略的字段沿用当前值。
- 试算绕过正式布局的尺寸缓存，不提交图元、不改真实显隐、不释放焦点、不向帧诊断写入候选尺寸。自定义 `hint` 和可见性回调须无副作用，并通过 `shown()` 和属性读取候选值。在本帧进行试算前更新影响测量的业务数据。最终只对选中的方案调用一次 `apply()`，实际隐藏的子树会正常释放输入。
- `setSizeOverrides` 整体替换尺寸和诊断设置。对已有样式，可用 `setFixedWidth(button, 120)`、`setFixedHeight(button, 36)`、`setRequireFullText(button)` 独立更新。单轴像素设置会清除同轴的固定 em 值。多项更新可用 `updateSizeOverrides(button, [](auto& s) { s.minHEm = 1.5f; s.shrinkPriority = 1; })`，校验通过后一次提交。

#### 按窗口检查布局

保存 `auto token = host.onLayoutIssue(callback, true)` 的返回值可同时接收帧记录并显示边框，省略第二个参数只接收记录。`token.reset()` 释放最后一个令牌后取消订阅。UI 线程在每次布局完成后将 `const Mk::wg2::LayoutFrame&` 交给回调，跨回调使用时复制所需字段。

- `records` 使用 ImGui 屏幕坐标，按父索引和控件路径定位，包含有效字号、分配与裁剪范围、可取得的测量、提交和命中矩形。未知值为空。缓存回放用 `replayed` 标识。
- `issues` 用 `node` 和可选的 `sibling` 索引本帧记录，缺省索引为 `noLayoutNode`。`excess.w/h` 表示相应轴的超出量。同层冲突检查针对行、列、网格和换行中已知的交互范围。叠放与锚点允许重叠。
- `setRequireFullText(button)` 启用必读文案检查。有测量值时比较分配宽高和测量宽高，任一轴不足超过 0.01 px 产生 `TextTruncated`。它只控制诊断，不能保证文本实际排下。
- `setWarnOnCompression(button)` 显式开启自然尺寸警告，传 `false` 关闭。分配宽高比测量值少超过 0.5 px 时产生 `CompressedBelowHint`。也能定位直接布局的按钮和分到零尺寸的受检节点。若同一处已报告 `TextTruncated`，只保留该错误。用 `issue.severity() == LayoutSeverity::Warning` 区分警告与错误，允许缩小的波形可保持默认关闭。
- 查看祖先布局缺口时，从目标记录按 `parent` 追溯到 `noLayoutNode`，并核对实际 `hit` 的宽高。未收集到的区域保持未知，空问题列表只表示已启用的检查通过。

#### 自绘子项和裁剪

单个自绘主体可以调用 `reportLayoutItem(body, hit)`，重复调用会覆盖同一条记录。多个子项在绘制时逐一调用 `reportLayoutPart`，会追加带父索引的 `LayoutRole::Part` 记录。使用稳定的局部结构名，避免写入用户正文、文件路径或其他隐私信息。以下矩形使用屏幕坐标，`natural` 为省略前测量的 `Size`。

~~~cpp
reportLayoutPart("title", titleBox, {.measured = natural, .requireFullText = true,
    .requireUnclipped = true, .checkOverlap = true});
reportLayoutPart("badge", badgeBox, {.hit = badgeBox, .checkOverlap = true});
~~~

子项主体和命中区超出父节点的分配范围会报告 `Overflow`。命中区按祖先和当前窗口 Canvas 裁剪后再检查同父级的 `HitConflict`。当两个子项都启用 `checkOverlap` 时，检查可见主体相交并报告 `PartOverlap`。装饰叠层可设 `allowOverlap` 排除相交检查。滚动区边缘通常允许裁剪，仅对需要完整显示的主体设置 `requireUnclipped`，裁剪损失超过 0.5 px 时报告 `Clipped`。在对应的 `pushClip` 和 `popClip` 之间上报。

`reported` 表示该记录由应用主动上报。几何缓存命中时不执行自绘回调，父记录标记 `replayed`，不复制旧帧的子项或命中区。依赖动态文本或交互上报的控件应按需重新绘制。未订阅时上报入口不创建帧记录或路径。综合用法见[响应式布局示例](../examples/responsive_layout/main.cpp)。

### 7.2 内嵌子窗口

**【设计】** 内嵌窗口拥有自己的逻辑 ID、业务实例、控件、消息队列和焦点范围。父窗口负责供给矩形。内嵌窗口与宿主共享原生窗口、图形表面、交换链和绘制上下文。多个内嵌窗口的 ImGui 标识用各自稳定的逻辑身份隔离。

| 位置 | 初始几何 | 拖动行为 |
|---|---|---|
| `Mk::Embedded::top(h)`、`bottom(h)` | 占一条水平区域，高度 h | 拖水平分隔条改变高度 |
| `Mk::Embedded::left(w)`、`right(w)` | 占一条竖直区域，宽度 w | 拖垂直分隔条改变宽度 |
| `Mk::Embedded::fill()` | 在中央内容布局中占用剩余空间 | 跟随父区域伸缩 |

**【边界】** 普通边缘停靠按上、下、左、右求解。同边按登记顺序由外向内排列。上下贯通整个初始内容宽度，左右使用扣除上下后的高度。分隔条宽度计入布局，隐藏项同时释放分隔条。每个中央区域只有一个填充位置。同区再次停靠到填充位置时加入同一页签组，组内只显示选中页。其他普通内容仍按登记顺序参加中央布局。分割树显式调整后按其分割顺序求解。

~~~text
工作台内容区
┌──────────┬──────────────────────────┬──────────┐
│          │ 工具栏                    │          │
│   导航   ├──────────────────────────┤   属性   │
│   240    │ 编辑器，填充中央剩余区域   │   320    │
├──────────┴──────────────────────────┴──────────┤
│ 日志，底部 200                                  │
└────────────────────────────────────────────────┘
~~~

例中内容区为 `1440 × 900`，三条分隔条各 4，工具栏高 48，中央纵向间距 8。日志占用 200 高度，上方余 `900 − 200 − 4 = 696`。中央宽度为 `1440 − 240 − 320 − 8 = 872`，编辑器最终获得 `872 × 640`。隐藏属性窗口后编辑器宽度增至 `1196`。

**【边界】** 拖动分隔条时同时满足两侧最小、最大约束。空间不足时先压缩有伸缩能力的部分，再压缩可调停靠区至最小值。仍不足时按父区域裁剪并保留期望尺寸，恢复空间后重新求解。不得出现负宽高、越界命中或因取整引起的逐帧往返跳动。

### 7.3 浮动窗口与模态

**【设计】** `Mk::Floating().size(w,h).center()` 创建独立原生宿主。初始大小按逻辑单位解释，居中参考父窗口所在屏幕上的可见矩形。父窗口内嵌时先把该区域换算到桌面坐标。浮动窗口可以跨显示器，独立缩放、限帧和呈现，不消耗父内容区空间。普通浮动窗口的从属关系只规定生命周期，不自动产生模态。

**【边界】** `.modal()` 仅用于浮动窗口。显示时记录原焦点，阻止所属顶层窗口树中模态分支之外的鼠标、键盘和快捷键操作。独立顶层窗口仍可操作。嵌套模态由栈顶接收输入。隐藏或关闭模态后恢复仍有效的焦点。模态期间不得停靠该窗口。显示模态不启动嵌套主循环。

### 7.4 输入路由、中文输入与 DPI

由 UI 线程集中接收原生事件，每条事件只处理一次。平台级退出、显示器和设备通知先交引擎，窗口输入按以下次序处理。

~~~text
SDL 窗口 ID → 有效原生宿主及代次 → 选择绘制上下文
            → 检查模态范围与指针捕获 → 目标逻辑窗口 → 控件
~~~

- 新按下按顶层可交互项命中。拖动由起始按下的控件捕获，直到松开、取消或节点失效。装饰层可以显式穿透。子控件消费后不再重复触发祖先命令。
- 键盘由当前焦点节点接收。未消费的快捷键沿逻辑窗口祖先方向处理。切换上下文后恢复原调用环境。外部失焦、窗口隐藏、节点移除必须释放失效捕获。
- 同时仅有一个文本输入所有者。组合输入、候选区域、剪贴板和提交文本随焦点路由。内嵌坐标累加到宿主再转换到平台要求的坐标，缩放只执行一次。输入法启停由平台适配层统一负责。
- 布局用逻辑尺寸，交换链用实际 framebuffer 像素尺寸。跨屏时更新字号、字体版本、测量、裁剪与像素尺寸，不重复乘 DPI。记录路由 ID 和时间，诊断日志不保留输入正文。
- 文件选择回调复制结果，区分成功、取消和错误，通过目标发送端投递。窗口关闭后迟到结果失效。系统窗口操作使用平台实现提供的有效宿主。

#### 独立控制缩放和客户区下限

~~~cpp
host.setScalePolicy({.followDpi = true, .scaleWithWindow = false,
                     .designFontSize = 16.f, .userScale = 1.25f});
host.setMinimumClientSize({800, 720});
~~~

显式策略按设计字号、用户比例、启用的所在显示器 DPI 比例和窗口尺寸比例相乘。不要预乘主屏比例。上例在 150% 显示器上为 30 px，拖动窗口保持 30 px。`rescale(px)` 指定目标有效字号，在帧边界按当前比例反算用户缩放。`scalePolicy()` 返回当前显式策略，旧接口 `setAutoScaleFont` 恢复原有联动开关。

`Mk::Window<T>` 构造时同步装配控件并执行 `init()`。各浮窗可以独立设置策略。如需在打开时沿用主窗设置，可在子窗构造完成后执行 `if (auto policy = main.host().scalePolicy()) child.host().setScalePolicy(*policy);`。这样只复制一次，子窗仍按所在显示器计算 DPI。若要让已打开的浮窗持续跟随用户缩放，在应用设置变更时向各窗分发策略。

`Mk::Floating{}.minimumClientSize({800, 720})` 可在建窗时声明下限。原生窗口的 `minimumClientSize()` 返回请求的物理像素，标题栏和边框另计。`clientSizeLimits()` 同时返回已应用的 `effective` 与工作区内可用的 `available`。换算到 SDL 窗口坐标时向上取整，超过可用工作区时限制到实际容量。回调内修改在下一帧生效，最大化和最小化时等恢复普通窗口再应用。`clearMinimumClientSize()` 清除显式约束，恢复原生后端默认的 100 × 60 窗口单位。内嵌面板使用布局约束。

<a id="docking"></a>

## 8. 停靠、浮动与布局持久化

### 8.1 分割、页签和所有权

停靠区使用二叉分割描述。内部节点记录分割轴与比例，叶子记录有序页签和活动页。拖到页签栏合并，拖到边缘分割，拖分隔条更新比例。空叶子删除后合并多余分割节点。

**【设计】** 停靠布局只引用已存在的逻辑窗口 ID。分割和页签决定矩形及可见性，不拥有业务窗口。一次操作不能让一个窗口同时占两个停靠位置。允许同一逻辑父窗口内的移动、合并、拖出和停回。跨业务父窗口移动涉及关闭范围变更，本设计不开放隐式换父。

~~~cpp
inspector.floatOut();
inspector.dock(Mk::Embedded::right(320));
~~~

### 8.2 承载方式切换

**【边界】** 切换请求排到当前回调、树遍历和帧生成完成后的安全时机。对一个窗口的重复目标合并，关闭请求优先。切换只替换承载资源，不能再次构造业务对象、重建已挂载的控件树或重新订阅事件。

| 阶段 | 从内嵌转为浮动 | 从浮动转为内嵌 |
|---|---|---|
| 预检 | 确认对象存活、允许拖出，记录原停靠位置 | 检查父窗口、停靠区域、尺寸约束和模态状态 |
| 准备 | 创建隐藏的 SDL 窗口、表面、绘制上下文和呈现资源，确认可用 | 计算候选停靠布局，准备宿主字体、纹理和输入映射 |
| 切换 | 在一次提交中移出旧位置，绑定新宿主，重新排列父区域 | 停止旧宿主收帧，把同一逻辑实例加入父布局，移交输入和帧请求 |
| 更新 | 递增宿主绑定代次，更新内嵌后代，重算 DPI、布局和缓存 | 递增绑定代次，重新裁剪子树，唤醒父宿主 |
| 收尾 | 原宿主的新帧移除该面板，启用浮动窗口 | 等待旧宿主的提交和呈现释放回执，销毁其平台资源 |

准备失败时不提交切换，释放临时资源，原位置和实例保持不变。错误报告包含窗口 ID、请求方式和失败阶段。提交后忽略旧宿主的迟到输入和过期帧，仍接收必要的资源释放回执。设备丢失按[第 13 节](#render)处理。

**保留** 业务实例地址、`WindowId`、逻辑父窗口、强类型视图及其绑定的根、节点身份、页面选择、模型、编辑缓冲、订阅、消息队列和发送端。**重建** 与宿主绑定的绘制状态、原生输入映射、物理像素尺寸和几何缓存。活动拖动先安全结束，组合输入按平台完成或取消，禁止把同一文本提交两次。持久焦点按控件路径恢复。仍独立浮动的后代保留自己的宿主。

### 8.3 保存与恢复

窗口桌面位置与内容布局分别保存。保存有效的非零窗口尺寸，校验显示器工作区。首次打开、显示器移除或位置完全移出工作区时，将窗口安置在可操作的工作区内。

**【边界】** 应用显式启用持久化并提供稳定业务键。记录格式版本、窗口键、父键、承载方式、浮动矩形及显示器、边界尺寸、分割比例、页签顺序和选择。持久化文件不写内存地址、临时槽号、运行时代次或本地化标题。多开时使用不同业务键。

恢复时先解析并验证版本、重复键、环、父关系、尺寸和比例，完整有效后一次提交。无效记录报告原因，不部分覆盖当前布局，不尝试解析旧格式。持久化由应用选择保存时机和位置。框架默认释放资源，不擅自写业务文件。

<a id="lifetime"></a>

## 9. 生命周期与资源所有权

### 9.1 创建与挂载

**【设计】** 框架对所有窗口采用相同状态机。逻辑可见性、有效可见性和宿主是否具备呈现条件分别记录。

~~~text
预留身份 → 准备承载资源 → 构造业务对象 → 提交挂载 → 已发布且隐藏
                                                        ↕
                                                      已显示
隐藏或显示 → 关闭决策 → 停止接收 → 解绑并释放控件树 → 析构业务实例 → 等待宿主释放 → 注销
~~~

1. UI 线程校验父身份及承载约束。预留实例 ID，建立逻辑窗口、事件通道和队列。准备原生宿主或确定内嵌位置。尚未发布的对象不能参与外部查询和调度。
2. 在稳定地址执行一次 `T(w)`。按声明顺序先构造被借用的模型、控制器和资源，再以 `w.mountLayout(...)` 的返回值初始化对应视图成员。逻辑窗口此时已构造并持有根，写入初值、预留位置并建立视图所需的本窗关联。业务构造函数体可以用 `window[]` 绑定回调和刷新属性。构造返回前不派发外部动作。
3. 校验所有直接内容项。父到子建立链接和窗口归属，子到父完成框架内置组件装配。每个挂载实例只处理一次。跨窗口连接等相应的 `create` 或 `createChild` 完成后进行。
4. 发布前再次检查父窗口状态。成功才加入注册表可见范围和下一轮调度。运行中新增的窗口不能重入当前遍历。
5. 业务构造函数抛出异常时，C++ 会先析构已完成构造的业务成员。视图析构不触碰借用对象。框架撤销未发布的位置并销毁窗内已构造的根。清理期间禁止调用业务回调，控件析构函数只释放自有资源，不能访问借用对象。业务构造成功后若挂载提交失败，先使视图失效、撤销已建立的链接、释放各根，再析构业务实例。两条失败路径都不发布窗口，已构造对象只销毁一次，宿主资源进入安全回收。

<a id="layout-changes"></a>

### 9.2 增删、替换与显示

每次 `mountLayout` 创建独立内容并返回绑定到该内容的视图。同一父节点下的静态子项 ID 在编译期检查。多次独立调用形成的同窗直接根在登记时检查 ID，重名则拒绝本次操作，已存在的根保持原状。需要改变位置时用 `setPlacement`，需要换内容时用 `replaceLayout`。

| 使用对象 | 有效范围 | 发生替换或移除时 |
|---|---|---|
| `CounterUI::View window` | 类型固定，绑定所属逻辑窗口和本次挂载的根 | 旧视图及其副本立即失效，`valid()` 返回 `false`。同类型替换可用返回值更新成员 |
| `window["id"_id]`、`window.root()` 的结果 | 借用真实控件，受所在根及该子项寿命约束 | 停止使用旧引用。再次通过有效视图取得需要的控件 |
| `window.slot()` 的结果 | 窗口身份、位置索引与位置代次共同确定 | 原位替换保留位置。移除、关闭使该位置句柄失效，槽复用时递增代次 |
| `node.weak()` | 校验窗口、所属根和目标节点的身份及代次，不持有对象 | 旧目标被撤销后 `get()` 返回空，即使新内容使用相同路径也不能命中 |

**【约定】** 构造和绑定期间，本窗视图和节点弱引用可在 UI 线程访问已就位的待提交节点。外部须等待窗口发布。弱引用的 `get()` 结果只在当前调用内借用。执行可能移除目标的操作后须重新取用。动态子项还要验证其容器和槽位的代次。移动位置、显隐、停靠和浮动均保留原根及视图。

**【边界】** 通过失效视图取根、下标访问、取位置或转发窗口操作时，抛出 `std::logic_error`，不得解引用旧内存。可能提前移除的内容先检查 `valid()`。可以用同类型的新视图给已失效的成员赋值。赋值和析构均不访问旧根，也不发起解绑。

原位替换先校验位置并构造新根，允许沿用被替换根的 ID。跨窗、位置无效或 ID 冲突时，创建与替换抛出 `std::invalid_argument`，原内容保持有效。新根构造失败也保留原内容。对无效位置执行移除或调整返回 `false`。替换成功后旧内容立即停止接收新操作，新内容保留位置、顺序、对齐和锚点，采用自身尺寸与伸缩权重。业务通过新视图绑定事件。框架等正在执行的回调和遍历退出后才释放旧对象。

| 发生时间 | 本次布局 | 下一次安全提交 |
|---|---|---|
| 布局前的消息、快捷键、业务更新 | 提交已完成的结构变化，使用最新属性 | 无需重复执行 |
| 测量或绘制期间新增、替换、切换策略 | 继续使用稳定快照，已撤销的旧项不再开始绘制 | 按调用顺序提交变更 |
| A 的回调移除尚未绘制的 B | 标记 B 失效，本帧跳过 B | 完成解绑，释放框架拥有的对象 |
| A 移除自身 | 当前回调安全返回，不再开始新操作 | 到达无读者边界才可回收 |
| 绘制中请求下一帧 | 本帧完成，不清掉新请求 | 依据最新版本再更新一次 |

**【边界】** `show()` 和 `hide()` 改变目标的显示意愿。内嵌项还要求宿主可见、祖先允许显示且所在页签活动。父窗口隐藏后，内嵌子项保留各自显示意愿。普通浮动子窗保持独立显示状态。模态窗口的所属分支隐藏时先解除模态并隐藏该模态窗。隐藏、最小化、非活动页均保留对象和消息处理能力。显示后第一帧使用最新状态。

### 9.3 关闭、退出与默认清理

关闭决策必须早于关闭队列。默认允许关闭。业务只在需要时显式登记决策函数，例如可重复显示的检查器。

~~~cpp
window.onCloseRequest([] {
    return Mk::CloseAction::Hide;
});
~~~

| 决策 | 结果 |
|---|---|
| `Reject` | 保持原状态，订阅和队列继续有效 |
| `Hide` | 只隐藏，保留实体、数据和消息 |
| `Close` | 进入不可逆关闭阶段，所有从属窗口一起收尾 |

**【边界】** 用户直接关闭子窗口时询问该窗口。父窗口确认关闭后，后代按树整体结束，子窗口的“关闭时隐藏”不能阻断父窗口退出。业务需要保护未保存工作时，在所属顶层的关闭决策中集中处理。异步确认先拒绝本次请求，收到结果后重新发起，禁止阻塞 UI 等待对话框。`en.quit()` 在所有顶层完成退出决策后统一提交，任何拒绝或仅隐藏决策均不启动全局销毁。全部顶层真正销毁后主循环返回。

**关闭顺序**

1. 把目标子树标记为关闭中，对外查询失效，拒绝新子窗口、承载切换和新消息。取消未开始的任务，包括当前批次剩余项。允许正在执行的回调返回。
2. 解除捕获、模态和焦点，停止该分支的后续帧。通知关联工作取消，停止外部订阅。窗口拥有的工作不得等待 UI 确认才能退出。
3. 后代窗口先完成收尾。各逻辑窗口在承载仍有效时触发已登记的 `window.onClosing(fn)`，供应用读取最后布局。通知返回后使本窗所有强类型视图、位置句柄和节点弱引用失效，禁止开始新的业务回调。
4. 清除事件通道和控件回调，断开页面绑定、资源借用及父子链接。按子先父后解绑，逻辑窗口释放所有根及等待回收的旧内容，保证每个对象只析构一次。
5. 析构业务实例，释放业务资源和 GPU 逻辑句柄。成员视图析构时不得访问根。已发布帧需要的像素和纹理由渲染系统继续持有。内嵌窗口不得销毁共享宿主。
6. 独占原生宿主的窗口等待异步释放回执。随后在平台线程释放绘制上下文、表面和原生窗口，最后回收注册槽。其他窗口继续处理输入和任务。

<a id="resources"></a>

### 9.4 类型化资源与 RAII

**【设计】** 需要访问业务资源的控件在描述中用 `.borrow(object)` 声明借用。框架从具名对象推导类型，保留 `const`，拒绝临时资源和裸指针实参。描述只在创建过程中转交借用信息。控件不复制或释放资源，未声明借用的控件无需额外存储资源指针。

~~~cpp
struct TrainingState {
    std::string status = "等待训练";
    float fraction{};
};

struct TrainingActions {
    std::function<void()> cancel;
};

namespace TrainingUI {
    auto layout(TrainingState& state, TrainingActions& actions) {
        using namespace Mk::ui;
        return column("training"_id)
            .borrow(state)
            .children(
                label("status"_id, state.status).borrow(std::as_const(state)),
                progressBar("progress"_id).borrow(std::as_const(state)),
                button("cancel"_id, "取消训练").borrow(actions)
            );
    }
}

struct TrainingPanelWithResources {
    TrainingState state;
    TrainingActions actions;
    using View = decltype(TrainingUI::layout(state, actions))::View;
    View window;

    explicit TrainingPanelWithResources(Mk::window& w)
        : window(w.mountLayout(TrainingUI::layout(state, actions))) {
        using namespace Mk::ui;
        actions.cancel = [this] { state.status = "取消中"; };
        window["cancel"_id].onClick([this] {
            auto* a = window["cancel"_id].resource();
            if (a && a->cancel) a->cancel();
            refresh();
        });
        refresh();
    }

    void refresh() {
        using namespace Mk::ui;
        const auto& current = *window.root().resource();
        window["status"_id].text = current.status;
        window["progress"_id].value = current.fraction;
    }
};
~~~

**【约定】** 布局函数带有资源参数时，在业务类中用已声明的成员推导 `View`。`decltype` 不读取成员，也不会执行挂载。`resource()` 返回当前借用指针。根借用可写状态，标签和进度条只能读取状态，取消按钮借用动作。各项借用独立，更新根的借用不会自动重定向子项。同类型换绑用 `node.rebind(other)`，在 UI 安全边界逐项完成后才能释放旧资源。绑定期间资源必须存活且地址稳定。业务字段改变后显式写入受控属性，控件解绑时框架清空借用。

| 数据或资源 | 所有者和释放规则 |
|---|---|
| 文本、向量、普通状态 | 按值作为成员，按 C++ 析构顺序释放 |
| 独占模型、解码器、文件 | 用 `unique_ptr` 或持有专用释放器的 RAII 类，原始句柄包装类禁止无意复制 |
| 共享不可变结果 | 允许多个消费者持有只读快照，不能借此强持有窗口 |
| 控件树与借用 | 逻辑窗口独占根，父容器拥有子项。成员视图与节点弱引用都不延长目标寿命。共享借用的资源只由其所有者释放一次 |
| 订阅令牌 | 令牌销毁自动退订，窗口关闭使外部令牌失效 |
| 后台任务 | 服务持有输入和结果，按停止令牌协作取消，退出时间受控 |
| GPU 纹理与字体 | RAII 句柄释放逻辑引用，实际 GPU 对象等最后一次依赖结束后回收 |

<a id="messages"></a>

## 10. 窗口通信与跨线程投递

### 10.1 依赖方向

**【设计】** 业务模块只依赖 MKUI 和必要的消息定义。入口负责选择目标。窗口不需要导入兄弟窗口的类、资源类型或控件路径。

~~~text
main ──▶ app.main      ──▶ app.messages
     ├─▶ app.training  ──▶ app.messages
     └─▶ app.log       ──▶ app.messages
~~~

~~~cpp
export module app.messages;
import std;

export struct SetStatus { std::string text; };
export struct AppendLog { std::string text; };
export struct Progress {
    std::uint64_t task;
    std::uint64_t sequence;
    float fraction;
};
~~~

~~~cpp
namespace ToolbarUI {
    auto layout() {
        using namespace Mk::ui;
        return row("toolbar"_id).margin(0).spacing(8).children(
            button("open"_id, "打开训练"),
            button("save"_id, "保存"),
            label("status"_id, "就绪")
        );
    }

    using View = decltype(layout())::View;
}

struct App {
    std::function<void()> openTraining;
    ToolbarUI::View window;

    explicit App(Mk::window& w)
        : window(w.mountLayout(ToolbarUI::layout())) {
        using namespace Mk::ui;
        window["open"_id].onClick([this] {
            if (openTraining) openTraining();
        });
    }

    void onMessage(SetStatus msg) {
        using namespace Mk::ui;
        window["status"_id].text = std::move(msg.text);
    }
};

// Training 的成员
std::function<void()> openSettings;
Mk::Sender<SetStatus> status;
Mk::Sender<AppendLog> log;

void reportFinished() {
    const bool statusQueued = status.post(SetStatus{"训练完成"});
    const bool logQueued = log.post(AppendLog{"训练任务已结束"});
    // 完成记录由任务服务持有。闭窗时通知可以无人接收。
    if (!statusQueued || !logQueued) recordDeliveryMiss();
}

// Log 的成员
void onMessage(AppendLog msg) {
    appendLine(std::move(msg.text));
}
~~~

上述片段对应[第 3 节](#workspace)的工作台。`ToolbarUI::layout()` 描述包含 `open`、`save` 和 `status` 的工具栏。`App` 构造时连接按钮，入口在创建训练窗口后设置 `openTraining`。收到消息时，`App::onMessage` 直接通过成员视图更新标签。训练窗口的 `status` 是消息发送端。`recordDeliveryMiss` 和 `appendLine` 由应用定义。`onClick` 重复登记会替换原处理函数。同窗需要多个订阅者时用 `window.events()` 在 UI 线程同步派发，按订阅令牌管理寿命。

### 10.2 发送端和队列

消息按值或拥有明确寿命的只读快照交付。引擎在 UI 线程按实例 ID、代次和关闭状态再次确认接收者。禁止捕获跨线程控件引用、窗口裸指针或将失效对象放进待执行闭包。

**【设计】** `handle.endpoint<M>()` 在编译期检查 `T::onMessage(M)`。发送端只公开消息类型。内部保存目标 `WindowId`、队列弱引用和由接收类型生成的无捕获派发函数。A 持有 B 的弱句柄，B 持有发往 A 的发送端，双方都不延长对方生命周期。控制器避免在响应消息时无条件回发同一命令。

| 动作 | 结果 |
|---|---|
| `post` 返回 `true` | 消息已入队。主循环运行且目标保持有效时派发一次。业务成功需要单独回执 |
| `post` 返回 `false` | 消息未入队。空端点、关闭、容量或分配失败均显式失败，不在调用者线程上执行 |
| 入队成功后平台唤醒失败 | 保留已接收任务，记录诊断并限制最长等待。调用方无需重复发送 |
| 目标窗口隐藏、最小化或等待首帧 | 继续派发。更新状态不会强制显示窗口或抢焦点 |
| 目标已开始关闭 | 取消尚未开始的任务，后续发送失败。已开始的回调返回后收尾 |
| 消息处理抛出异常 | 在单条消息边界记录目标和错误，继续其他任务，不自动重发 |

**【约定】** 同一窗口按成功入队顺序处理，跨窗口不建立全局顺序。先入队再唤醒，清空唤醒标志与判断积压使用同一同步边界。只在锁内移动队列记录，锁外调用用户代码并释放捕获对象。每轮先为全部窗口确定有限批次，再轮转处理。回调中新增的消息留到下一轮。

### 10.3 高频数据与积压控制

| 类型 | 处理方式 | 必须保证 |
|---|---|---|
| 用户命令、取消、完成 | 有界 FIFO，拒绝时返回失败 | 不合并不同命令。可靠结果由服务按任务 ID 保存，可查询确认 |
| 进度、波形 | 每个任务流维护最新值、递增版本、是否已有通知 | 写值和置位同步，消费后清标志并重查版本。投递失败时清除待通知标志。旧任务或旧序号不能覆盖最终结果 |
| 日志 | 按批次保留顺序，显示端虚拟化 | 业务选择保留上限，截断时显示丢弃数量 |
| 绘制快照 | 每个原生宿主最多一份未取走的最新快照 | 不替换已取走的帧，不随帧丢弃纹理操作、释放命令和回执 |

发送端解决跨线程通知，业务服务负责数据正确性。音频采集、训练和推理使用自身时钟，不能依赖 UI 帧率或下一次绘制才能完成。

<a id="dirty"></a>

## 11. 属性、增量布局和虚拟化

### 11.1 属性写入和失效范围

**【设计】** 可影响 UI 的公开属性使用受控赋值。`window["status"_id].text = "完成"`、`window["progress"_id].value = 0.68f` 在 UI 线程比较新旧值，改变时根据该属性的影响标记失效并唤醒宿主。读接口返回值或只读引用，不允许绕开写入通知长期持有可修改引用。模型和外部资源的任意内部写入无法自动检测，需由业务事件把新值交给属性系统。

~~~cpp
enum class Dirty : std::uint8_t {
    None      = 0,
    Measure   = 1 << 0,
    Layout    = 1 << 1,
    Paint     = 1 << 2,
    Structure = 1 << 3
};
~~~

| 变化 | 初始影响 | 传播和复用 |
|---|---|---|
| 相等赋值 | 无 | 不产生额外帧 |
| 文字颜色、悬停、固定尺寸进度 | Paint | 复用尺寸和矩形，更新相关绘制输入 |
| 文本、字号、换行约束 | Measure + Paint | 重新测量。期望尺寸改变才通知依赖它的容器 |
| 位置、对齐、伸缩 | Layout + Paint | 重新分配受影响的兄弟矩形。可用宽度改变可能进一步触发换行测量 |
| 外边距、显隐、容器间距 | Measure + Layout + Paint | 更新父容器可用区和可见项目序列 |
| 新增、移除、替换 | Structure | 重建受影响的直接子项顺序，更新挂载、布局及交互状态 |
| 主题、DPI、字体、宿主变更 | 对应依赖代次改变 | 颜色变化只失效绘制，字体和尺度变化连同测量一起失效 |

**【约定】** 每个逻辑窗口维护本地变更版本和去重的待处理子树。首次置脏入队，同批多次写入合并。上行传播仅到不再依赖变化尺寸的祖先。固定尺寸容器内部仍须重排。下行只在矩形、测量约束或内容依赖变化时重新求解。嵌套窗口把更新需求汇总到所属原生宿主，不让一个窗口的版本变化清空其他窗口的缓存。

### 11.2 缓存正确性

测量函数不发命令、不改模型。更新依赖布局的状态要在测量前完成。时间驱动动画使用实际经过的时间，暂停和恢复后不按漏掉的帧数追赶。

**【设计】**

1. 在本次布局开始前固定属性版本、活动页面、测量输入和动态值。拉取式文案只读一次，测量与绘制复用同一文本。只读提供者必须轻量、无副作用。引擎收到内容变化通知后才重新取值。
2. 尺寸缓存至少区分可用空间、内容版本、字号与字体代次、样式尺寸、显隐和相关子项版本。布局缓存再区分容器尺寸、分配规则和子项顺序。嵌套布局不能每进入一层就递增全局失效版本。
3. 静态几何只在声明可缓存且样式、纹理、字体、尺度、裁剪和绘制环境满足重用条件时回放。纯平移更新位置和裁剪。焦点、编辑、拖动、弹出层和活动动画依赖当前帧，必须保留必要的交互提交。
4. 帧末只清除本轮已消费的版本。回调中新产生的失效、异步结果和动画续帧保留到下一轮。UI 主线程可以复用测量结果，仍需在宿主出帧时提交可见交互项，保证悬停、键盘导航和输入连续。

### 11.3 大数据与性能边界

日志、列表和表格按可见行提交。选中项、编辑缓冲和滚动锚点以业务键保存。排序和过滤后重新定位，不能按复用的屏幕行号取回旧行状态。

**【边界】** 固定行高直接计算可见区间。可变行高使用带累计高度的索引，支持按滚动偏移定位和更新行高。目录树只展开当前展开分支的可见序列。按需包含键盘导航、选区起点、滚动目标和少量预留行。首轮建索引、过滤和排序单独计费。

| 稳态操作 | 设计目标 | 适用边界 |
|---|---|---|
| 固定高度列表 | O(1) 定位，O(V) 提交 | V 含预留和必须额外提交的行 |
| 可变高度列表 | O(log N) 定位，顺序提交 V 行 | 已有高度索引，行高修正后保持滚动锚点 |
| 窗口直接项存活检查 | N 项共 O(N) | 每项槽位校验 O(1)，不含实际测量和绘制 |
| 结构稳定的静态树 | 不重复构建 Builder 描述，不因父链接逐项分配低频数据 | 文本、纹理、用户回调仍可能分配 |
| 局部变化 | 复用无关分支的测量与排列 | 字体、换行宽度或全局尺寸变化可能影响整棵可见子树 |

这些是设计目标，不能据此推断帧率或断定 UI 树是当前程序的主要瓶颈。实际耗时按[第 15 节](#acceptance)分段统计。

<a id="scheduler"></a>

## 12. 线程与按需调度

### 12.1 唯一写入方

UI 主线程拥有可变 UI 状态，业务服务独立执行耗时工作，一个渲染线程轮转处理所有已就绪宿主。

| 负责人 | 可以修改 | 交付给另一线程的内容 |
|---|---|---|
| UI 主线程 | SDL 窗口和事件、逻辑树、焦点、队列消费、属性、布局、ImGui 上下文 | 不可变帧快照、资源操作和承载变更指令 |
| 业务线程 | 自己的计算状态、任务结果与版本 | 类型化消息或具有明确寿命的只读快照 |
| Vulkan 渲染线程 | 设备、交换链、上传、命令录制、队列提交、呈现和回收 | 完成回执、重建请求、时间记录和错误 |

线程间不传控件、窗口借用引用或活动绘制上下文。执行用户代码时不得持有引擎注册表锁或消息队列锁。UI 线程不等待某一窗口的 GPU 工作结束，释放通过异步回执推进。渲染线程不得同步调用 UI 业务回调。

### 12.2 调度单位

**【设计】** 逻辑窗口拥有消息队列、状态版本和自己的更新节拍。原生宿主拥有最终出帧、像素尺寸、交换链和呈现截止时间。内嵌窗口请求刷新时，宿主合并所有到期请求生成一帧。它不能独立交换图像。

示例中训练模块按 10 Hz 发布进度，内嵌波形按 60 Hz 请求动画。宿主以自己的呈现上限合成。训练模型不需要跟着波形重复计算。浮动波形拥有独立的呈现节拍。限帧同时受到宿主能力和实际呈现模式限制，不能推迟命令、关闭、任务结果或用户输入的派发。

### 12.3 主循环顺序

~~~text
选择最近截止时间，有任务则立即处理，否则等待事件
  → 处理等待函数取出的首事件和后续 SDL 事件
  → 轮转派发已经划定的有限消息批次
  → 接收渲染回执，推进关闭、挂载和停靠事务
  → 更新可见宿主的输入、模型快照、帧回调和快捷键
  → 提交本次测量前允许生效的属性与结构变化
  → 对到期宿主执行测量、排列、可见交互提交
  → 深复制帧数据并发布，保留本轮新增的失效
  → 回收安全边界内的失效对象，计算下次唤醒时刻
~~~

**【约定】** 帧回调只登记一次。快捷键、文件事件与模型更新均应在依赖它们的布局读取前完成。业务消息回调没有活动绘制帧，不得直接提交画布命令。动画未结束时请求续帧，结束即停止。无输入、无动画、无待处理任务时等待。最小化、隐藏或零像素时跳过无效呈现，保留消息派发和必要回执。恢复后提交最新状态，不补绘历史帧。

<a id="render"></a>

## 13. SDL3 与 Vulkan 异步渲染

### 13.1 原生资源与代次

SDL3 管理桌面窗口、事件、DPI、文本输入和系统服务。Dear ImGui 在 UI 线程生成绘制数据，MKUI 渲染器在独立线程消费。共享设备和图形管线按需复用。每个新增表面必须检查呈现支持、颜色空间、格式、像素范围、图像数与呈现模式。

**【设计】** 资源以原生宿主为分配单位。嵌入层级不增加 SDL 窗口、表面、交换链和 ImGui 上下文。逻辑窗口代次标识业务实例，宿主绑定代次标识承载切换，交换链代次标识尺寸和表面变化。每类回执校验自己关联的资源代次。过期帧不得覆盖新宿主，旧资源的释放通知仍须处理。

| 作用域 | 资源与复用要求 |
|---|---|
| 全局设备 | Instance、Device、队列、着色器、按格式缓存的管线、纹理目录。最后一个关联宿主释放后统一销毁 |
| 原生宿主 | SDL 窗口、绘制上下文、Surface、Swapchain、图像视图、像素尺寸、帧邮箱 |
| 在途帧槽 | 命令缓冲、取图信号量、提交 Fence、顶点与索引上传区。对应提交完成后再复用 |
| 交换链图像 | 呈现等待信号量及占用记录，按图像索引管理。提交 Fence 本身不能证明呈现已释放信号量 |
| 纹理版本 | 逻辑纹理 ID、代次、像素数据及上传依赖。保留到最后一个快照与 GPU 使用者释放 |

### 13.2 帧快照

UI 线程在源绘制数据有效时生成完整的 `FramePacket`。发布后只读，渲染线程不读取源控件、ImGui 当前上下文或业务对象。

| 分组 | 必须携带的数据 |
|---|---|
| 目标 | 原生宿主 ID、绑定和交换链代次、帧序号 |
| 绘制 | 顶点、索引、命令顺序、偏移、裁剪矩形、显示原点、逻辑尺寸、像素缩放 |
| 资源 | 逻辑纹理、具体版本、持有引用、上传依赖 |
| 命令 | 普通绘制、状态重置及已定义的采样操作。未知自定义回调在发布前明确报错 |
| 时间 | 输入、构建、发布、取走、录制、提交和呈现请求时间戳 |

字体图集和用户图像在更新时复制所需像素，未变的版本可共享。上传先于采样。帧被替换不得丢失资源创建、更新和销毁记录。静态几何缓存需要校验宿主、图集、纹理和样式代次。业务端只持有逻辑资源句柄。

### 13.3 提交、重建与故障

**【约定】** 同一队列的提交和呈现由渲染线程串行管理。只选有待绘制快照且资源可用的宿主。取图设置等待上限，图像暂不可用时给其他宿主机会并安排下一次尝试。成功取图后必须完成这次同步或安全回收。确认要提交时才重置 Fence。提交失败标记该帧槽异常，不等待永远不会发信号的 Fence。

| 情况 | 唯一处理规则 |
|---|---|
| 零像素、最小化 | 暂停取图，恢复后按实际像素尺寸生成新帧 |
| 快速拉伸、跨屏 | 合并尺寸变化，更新代次，淘汰未消费的旧尺寸帧，限制待回收代数 |
| `VK_NOT_READY` | 本轮让出调度，按完成通知或短期限重试，避免忙等 |
| `VK_ERROR_OUT_OF_DATE_KHR` | 禁用该代交换链，重新查询表面能力并重建 |
| `VK_SUBOPTIMAL_KHR` | 结束已取图像的同步，再安排重建 |
| `VK_ERROR_SURFACE_LOST_KHR` | 暂停对应宿主，待旧引用安全释放，由平台线程重建表面并检查呈现能力 |
| `VK_ERROR_DEVICE_LOST` | 停止该设备的新提交，记录诊断，结束受影响渲染域。不会重放业务命令 |
| 新表面不支持或无法确认安全释放 | 报告具体能力缺口，禁止发布不可用宿主或声称通过验收 |

**【边界】** [设备选择](../imgui_mk/src/vulkan_device.cpp)要求 `VK_KHR_swapchain` 和 `VK_EXT_swapchain_maintenance1`，并检查呈现栅栏功能。[交换链](../imgui_mk/src/vulkan_swapchain.cpp)在开启垂直同步时选择 FIFO。关闭垂直同步时依次选择设备支持的 MAILBOX、IMMEDIATE 或 FIFO。渲染线程依据提交和呈现的完成状态回收在途资源及旧交换链，再通知 UI 线程释放表面和平台窗口。分析卡顿时需分别记录各宿主的呈现间隔。

<a id="engineering"></a>

## 14. 工程、命名与 SDK 约定

### 14.1 模块边界

框架和消费方采用 C++23 命名模块。使用标准库的模块单元显式 `import std;`。消费方通过 `import mkui;` 使用公开类型。公开接口分区不包含第三方头，不出现 ImGui、SDL、Vulkan 或 Windows SDK 的原生类型和调用。后端实现放入实现单元，原生头放在全局模块片段。

| 责任 | 代码位置与约束 |
|---|---|
| 值类型、ID、控件高频状态 | [types.cppm](../imgui_mk/modules/types.cppm)，避免依赖系统图形头 |
| 控件协议、属性、测量与可见提交 | [widget.cppm](../imgui_mk/modules/widget.cppm)，缓存策略要保持输入正确 |
| 布局描述和真实容器 | [builder.cppm](../imgui_mk/modules/builder.cppm)、[layout.cppm](../imgui_mk/modules/layout.cppm)，公用测量和行列求解规则 |
| 内容布局和分割几何 | [window_layout.cppm](../imgui_mk/modules/window_layout.cppm)、[controls_dock.cppm](../imgui_mk/modules/controls_dock.cppm)，禁止另外持有业务窗口 |
| 页面与导航 | [controls_container.cppm](../imgui_mk/modules/controls_container.cppm)，装配目录和清除生成的回调 |
| 实例、挂载与调度 | [engine.cppm](../imgui_mk/modules/engine.cppm)、[window.cppm](../imgui_mk/modules/window.cppm)、[window_registry.cpp](../imgui_mk/src/window_registry.cpp)，单一发布入口 |
| 消息与订阅 | [events.cppm](../imgui_mk/modules/events.cppm)、[ui_queue.cpp](../imgui_mk/src/ui_queue.cpp)，区分同步订阅和异步投递 |
| 平台窗口和绘制 | [window_impl.cpp](../imgui_mk/src/window_impl.cpp) 与 [后端实现目录](../imgui_mk/src/)，分离逻辑窗口与原生宿主 |

主接口 [mkui.cppm](../imgui_mk/modules/mkui.cppm) 重导出各公开分区。SDK 中的模块源码位于 `share/mkui/modules/`，实现单元和平台私有头留在源码工程中。

### 14.2 业务代码约定

**【约定】**

| 主题 | 规则 |
|---|---|
| 命名 | 逻辑窗口参数用 `Mk::window& w`，主布局的视图类型统一命名为 `View`，成员命名为 `window`。独立挂载的其他视图按用途命名，如 `ContentView content;`、`StatusView status;` |
| 区域模块 | 根模块提供 `layout()`、`View` 和按需定义的 `bind(View& window, ...)`。嵌套区域只操作 `bind(auto& area, ...)` 收到的子树。见[分模块约定](#modular-ui)和[大型工作台](#modular-workbench) |
| 布局与模型 | 通过 `Mk::ui` 描述结构、初值和必要的资源借用。路径与格式化留在视图，业务模型不感知控件 ID、窗口或渲染 API |
| 实例 | 业务对象按值保存强类型视图。`Mk::window` 创建并持有唯一的控件树实例。可共享静态常量，禁止进程级可变控件 |
| 借用 | 被借用的成员声明在视图之前。视图在成员初始化列表中取得，回调在构造函数体中绑定。引用可提前移除的单个节点用 `weak()`，跨窗和跨线程只传值消息 |
| 按钮和事件 | `onClick` 设置唯一主处理函数。本窗广播使用本窗事件总线。跨窗和跨线程使用值消息 |
| 执行时间 | 耗时计算和阻塞 I/O 交给服务。测量与绘制只消费已准备好的状态，禁止等待业务线程 |
| 诊断 | 错误至少记录操作、窗口 ID 与代次、阶段和错误原因。区分入队、处理、提交、呈现请求和真实显示 |
| 保存 | 只保存应用明确选择的状态。保存键、显示标题、编译期路径和运行时 ID 分开管理 |

### 14.3 SDK 与项目操作

交付环境为 Windows x64、MSVC、C++23、静态运行库。Release 使用 `/MT`，Debug 使用 `/MTd`。包名 `mkui`，公开模块 `mkui`，CMake 目标 `Mk::mkui`。消费者用匹配的编译器、标准库模块、架构和运行库。仓库外消费工程不能依赖源码目录中的私有头或隐式搜索路径。

~~~cmake
find_package(mkui CONFIG REQUIRED)
target_link_libraries(workbench PRIVATE Mk::mkui)
~~~

生成 SDK 需要 CMake 4.5 或更高版本、Ninja、SDL3 3.4.22 静态目标和带 `glslc` 的 Vulkan SDK。项目内使用 Dear ImGui 1.93.1 核心与 SDL3 平台实现。渲染器位于 [renderer_vulkan.cpp](../imgui_mk/src/renderer_vulkan.cpp)，从框架的帧快照生成 Vulkan 命令。编译模块、静态库和 Gallery 应使用匹配的工具链与配置。

| 安装位置 | 内容 |
|---|---|
| `lib/cmake/mkui/` | 包配置与导出目标，消费工程把 `mkui_DIR` 指向此目录 |
| `share/mkui/modules/`、`lib/mkui/bmi/<配置>/` | 模块源及对应配置的编译产物 |
| `lib/` | `imgui_mk.lib` 与 `imgui.lib` |
| `bin/gallery.exe` | 单独安装的 `Gallery` 组件 |
| `docs/` | 使用说明、设计、验收范围、教程和归档索引 |

源码工程和独立 SDK 示例共用 [examples/targets.cmake](../examples/targets.cmake)。五个示例和十五个教程的构建方式见[安装与消费](../README.md#安装与消费)和[教程](../tutorials/README.md#构建与运行)。不同工具链和配置分别使用独立构建目录，依赖路径由本地环境提供。

<a id="acceptance"></a>

## 15. 验收与性能度量

**【约定】** 下表规定界面、窗口、输入、消息、渲染和 SDK 应满足的行为。每次验收记录运行环境、筛选条件、操作和观测结果。离线用例、真实窗口、硬件交互与性能采样分别记录。已完成的范围见[验收说明](mkui-acceptance.md)。

### 15.1 功能矩阵

| 编号 | 操作 | 通过条件 |
|---|---|---|
| UI-01 | 同一类型开两个计数器，交替点击、重置、关闭其中一个 | 每个逻辑窗口各自构造一棵树并绑定一次，数值独立。关闭时先释放本窗控件树，再析构业务实例 |
| UI-02 | 用 `window["buttons"_id]["add"_id]` 逐层访问，另测缺失、重复、跨分支同名 ID 和给标签绑定按钮动作 | 有效路径保留真实引用类型，缺失、歧义和错误控件接口均有编译期诊断，分支间不串用 |
| UI-03 | 同窗挂载工具栏、内容和状态栏，尝试重复根 ID，再按位置替换中间项 | 重名被拒且原树不变。替换返回新视图，旧视图及其副本失效，位置句柄仍可用，未替换的兄弟视图、顺序、焦点和编辑内容不变 |
| UI-04 | A 在点击时移除尚未绘制的 B、添加 C，再请求移除自己 | B 本帧不再绘制，C 下次布局只出现一次，A 能返回，旧位置句柄失效 |
| UI-05 | 分别在构造控件、业务绑定及提交挂载时注入失败 | 无半成品可查，不触发业务回调或访问已析构的资源。已构造对象各析构一次，其他窗口继续运行 |
| UI-06 | Gallery 遍历 30 页，切换主题、检查器显隐与分组，重复打开同一页 | 页数、顺序、标题、有效边界和导航一致，状态保留，回调及订阅不重复 |
| UI-07 | 两个控件借用同一资源，换绑后隐藏、恢复、关闭 | 旧资源不再被访问。关闭后借用清空，资源由所有者释放一次 |
| UI-08 | 页面嵌入卡片和复合组件，自定义访问函数公开多个子项 | 每个子节点访问一次，装配在内容就位后完成，清理按子先父后执行 |
| UI-09 | 用[多文件计数器](#modular-counter)依次增加两次、减少一次、重置，隐藏再显示后增加一次 | 窗口只登记 `root`，两个区域各绑定一次。含初值的显示顺序为 `0 → 1 → 2 → 1 → 0 → 1`，显隐不触发重新绑定 |
| UI-10 | 固定回调观察一个可替换的根。替换后移除并复用位置，分别触发旧回调和新回调 | 待提交节点在本窗首次刷新时可用。旧弱引用返回空，新回调只操作新节点，失效位置句柄不能删除新内容 |
| UI-11 | 构造完成后从普通成员函数、点击和消息处理函数访问同一窗口，在内嵌和浮动之间切换，再关闭 | 各处操作同一棵树。窗口操作转发至正确实例，切换后原视图仍有效，关闭后视图失效，析构不访问已释放的根 |
| LY-01 | 窗口高 700，上下留白各 12，工具栏 48、状态栏 24、间距 8 | 编辑区高 588，隐藏状态栏后高 620。恢复时不重复添加 |
| LY-02 | 宽 1000，按钮宽 96，右锚点 16，上锚点 12，再加宽 200 | 位置从 `(888,12)` 变到 `(1088,12)`。双边锚定项同步增加 200 |
| LY-03 | 固定 `120 × 36` 按钮叠在波形上，最上方有穿透装饰 | 按钮内文字外仍可点击，只触发一次。图表只在自己收到按下时拖动 |
| LY-04 | 运行第 7 节工作台尺寸例，拖分隔条，缩至极小再恢复 | 编辑区初始 `872 × 640`，隐藏属性后宽 1196。无负跨度和越界命中 |
| WD-01 | 属性面板反复浮动与停靠，切换时有在途帧和进度消息 | 逻辑 ID、模型、选页和发送端保持。无重复初始化、双重绘制或旧帧覆盖 |
| WD-02 | 拖出时模拟新表面创建失败，或同时发起关闭 | 失败时原承载完整，临时对象释放。关闭优先，未发布的宿主不可交互 |
| WD-03 | 打开嵌套模态，在独立顶层输入，再关闭模态 | 模态根树的非活动分支受限，独立顶层可交互，焦点安全恢复 |
| WD-04 | 按工作台示例点训练窗口的关闭按钮，再次显示训练窗口，最后关闭工作台并重建同名实例 | 首次只隐藏，保留模型。工作台确认关闭后参数窗先于训练窗销毁。独立监视器继续运行，旧句柄不能操作新实例 |
| WD-05 | 保存分割、页签和浮动位置，移除一台显示器后恢复 | 合法布局可恢复，标题栏可达。坏记录报告错误，无半套布局 |
| MS-01 | 隐藏所有窗口并从后台发送进度和完成消息 | 无需渲染即可消费，恢复第一帧显示最终值，无任务被重复执行 |
| MS-02 | 多生产者并发、嵌套投递、队列满、唤醒失败和处理异常 | 队列内顺序正确，重入任务进入下一批，失败语义可区分，其他窗口继续推进 |
| MS-03 | 任务在窗口关闭后迟到，随后复用同一注册槽 | 旧端点失败，未开始的任务取消，业务结果仍在服务中 |
| IN-01 | 双窗口输入中文、跨窗口拖动、切换不同 DPI 的显示器 | 输入和候选框归属正确，无重复提交、误触、错位或双重缩放 |
| GPU-01 | 持续更新字体与纹理，替换未消费帧，再关闭宿主 | 版本引用、上传和回收顺序正确，无悬空纹理、泄漏或未解决的验证错误 |
| GPU-02 | 高频调尺寸、最小化、取图暂不可用、表面失效后恢复 | 其他宿主持续调度，无永久等待，待回收资源有界，稳定后回落 |
| SDK-01 | 独立工程只用安装包和公开模块构建单文件计数器、多模块计数器与工作台 | 业务只用描述、强类型视图和静态 ID 完成控件创建与访问，无需命名生成的控件类型。导出目标、中文字体和应用布局均可用 |

相关用例可从 [Builder](../test/wg2_builder_test.cpp)、[控件树](../test/wg2_core_test.cpp)、[布局](../test/wg2_window_layout_test.cpp)、[调度与消息](../test/wg2_window_post_test.cpp)、[真实窗口](../test/wg2_window_post_native_test.cpp) 和 [导航](../test/wg2_nav_test.cpp) 的既有场景继续扩展。新承载切换、属性失效和资源闭环需按上表另补覆盖。

### 15.2 可重复的性能实验

固定硬件、驱动、Release 配置、像素尺寸、显示缩放、屏幕刷新率、字体、数据和呈现模式。建议预热 10 秒，采集 60 秒，重复三轮，记录样本数、中位数、P95、P99 和最大停顿。GPU 验证层检查与性能采样分开进行。

| 场景 | 对照与观测 |
|---|---|
| 空闲窗口、全部隐藏 | 主线程唤醒次数、空提交次数、CPU 占用、后台消息等待 |
| 宽树与深树 | 固定节点总数改变深度和分支数，分别统计构造、首次挂载、重复测量和稳态帧耗时 |
| 窗口直接项 10、100、1000 个 | 记录存活检查次数和每项访问耗时，确认没有逐项全表扫描 |
| 固定尺寸进度条、短文案变长、全局 DPI 改变 | 对比失效节点数、实际测量数、重排列数、布局缓存命中与文本测量次数 |
| 百万行日志 | 固定可见区，记录常驻控件数、每帧提交行数、滚动定位、峰值内存与索引成本 |
| 工作台输入和波形同时运行 | 对比内嵌及浮动两种承载下的输入等待、宿主出帧、快照字节和被替换帧数 |
| 循环切换承载并重建交换链 | 跟踪平台对象、纹理版本、在途帧、回收积压和关闭后存活数 |

分段记录 `输入到达 → UI 派发 → 测量 → 排列 → ImGui 提交 → 快照发布 → 取图 → 录制 → GPU 提交 → 呈现调用返回`。真实显示时间只有在具备观测能力时才报告。先检查输入正确性、峰值停顿和内存是否有界，再解释平均帧率变化。阈值依据基线波动和产品交互目标制定。

<a id="review"></a>

## 16. 维护与变更检查

修改一个模块时，应沿数据的所有权和使用位置识别受影响的场景。具体筛选方式见[定向用例说明](../test/README.md#按改动选择用例)。

| 变更 | 重点检查 | 对应入口 |
|---|---|---|
| 声明布局与访问控件 | 静态路径类型、重复 ID、单次构造、替换后旧视图和弱引用失效 | `Wg2Builder`、`Wg2PostNative.Typed*`、分模块计数器 |
| 页面和事件 | 默认装配、页面自删、嵌套订阅、解绑后回调失效 | `Wg2Nav`、`Wg2Comm`、Gallery |
| 窗口与工作区 | 父子释放、隐藏与关闭、停靠位置、浮动恢复和模态输入 | `Wg2Layout.Window*`、`Wg2P3`、工作台 |
| 异步调度和渲染 | 批次顺序、队列容量、过期快照、纹理版本和交换链回收 | `Wg2Post`、`Wg2PostCapacity`、`Wg2Acceptance` |
| SDK 与文档 | 安装清单、模块与库配置一致、独立消费、链接和示例路径 | `examples/`、`tutorials/`、`cmake/mkuiConfig.cmake.in` |

性能比较须固定窗口数、可见控件数、版本、设备和采样方法。对照[历史桌面记录](archive/mkui-acceptance-2026-12-13.md)时，先确认工作负载和统计口径相同。
