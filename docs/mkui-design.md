# MKUI 引擎与 UI 框架设计

**2026-12-15 · C++23 · SDL3 · Vulkan 异步渲染**

一个业务 `struct` 描述一扇窗口。`Mk::Window<T>` 持有稳定地址的业务对象，构造时完成注册和挂载。`Mk::View<T>` 让业务成员函数按静态路径访问本实例的控件。复用交互时写 `component(id, 实例).connect(业务对象)`，给控件提供绘制数据时写 `.bind(id, 资源)`。

> [工作台源码](../examples/workbench/main.cpp)提供纯 UI 和带业务两个构建目标。[验收范围](mkui-acceptance.md)记录对应构建的实测结果，[第 15 节](#acceptance)定义本设计的验收条件。

**直接看示例**　[单文件计数器](#counter) · [多文件计数器](#modular-counter) · [任务工作台的纯 UI 版](#task-pure) · [接入三种业务](#task-connected) · [逐项对比](#task-comparison) · [控件资源绑定](#resources)

## 阅读方式

| 标记 | 含义 |
|---|---|
| **【设计】** | 结构、公开接口与运行行为 |
| **【约定】** | 业务代码和框架共同遵守的命名、时序与所有权规则 |
| **【边界】** | 空间不足、内容失效、模式切换和资源回收等情况的处理规则 |

**目录**

| 应用开发 | 引擎实现 | 工程与验收 |
|---|---|---|
| [1. 窗口与组件](#scope) | [6. UI 树与数据结构](#tree) | [13. SDL3 与 Vulkan](#render) |
| [2. 单窗口完整示例](#counter) | [7. 布局与输入](#layout) | [14. 工程与 SDK 约定](#engineering) |
| [3. 工作台与子窗口](#workspace) | [8. 停靠、浮动与持久化](#docking) | [15. 验收与性能度量](#acceptance) |
| [4. Builder 与视图](#builder) · [多文件 UI](#modular-ui) · [任务工作台](#task-example) | [9. 生命周期与资源](#lifetime) | [16. 维护与变更检查](#review) |
| [5. API 与使用约定](#api) | [10. 通信](#messages) · [11. 增量布局](#dirty) · [12. 线程与调度](#scheduler) | [验收范围](mkui-acceptance.md) |

<a id="scope"></a>

## 1. 窗口与组件

### 1.1 同一套业务写法

**【设计】** UI 可以先独立显示。业务窗口只需声明标题和返回 Builder 描述的 `layout()`。需要操作控件时声明视图成员，需要接收业务对象时在组件上提供 `connect`。应用结构体无需继承框架基类、使用宏或编写窗口操作转发函数。

| 职责 | 窗口 | 可复用组件 |
|---|---|---|
| 业务定义 | `struct Workbench` | `struct TaskPanel` |
| 创建 | `using WorkbenchWindow = Mk::Window<Workbench>;` 后直接声明 `WorkbenchWindow app;` | 在父布局的 `children(...)` 中写 `component("training"_id, TaskPanel{"模型训练"})` |
| 视图成员 | `Mk::View<Workbench> window;` | `Mk::View<TaskPanel> ui;` |
| 结构 | `layout()` 组合区域、控件和组件 | `layout()` 描述自身，可继续嵌套组件 |
| 业务动作 | 可选 `init()` 处理本窗自己的交互 | 可选 `init()` 处理与业务无关的交互，`.connect(job)` 显式指定每个实例的业务对象 |
| 外部访问 | `app.show()`、`app["training"_id]`、`app->training` | `app["training"_id].ui["status"_id]`，也可调用组件的业务方法 |
| 身份与调度 | 独立窗口 ID、消息队列、焦点范围和更新节拍 | 所属窗口内的节点身份、局部根和状态，使用该窗口的宿主与调度器 |

**【约定】** 布局函数可以直接访问当前业务对象的成员。纯布局模块只返回描述，不导入具体作业。模型保存状态和业务规则，组件决定界面行为，父窗口决定组合关系。业务层只声明 `Mk::View<T>`，最终控件类型随 `layout()` 的返回类型推导。

### 1.2 入口和所有权

进程通过 `Mk::engine()` 取得唯一引擎。入口按 C++ 对象寿命持有窗口，调用 `show()`，最后进入一次 `Mk::engine().run()`。引擎记录非拥有的窗口身份与树链接，调度输入、消息和渲染。逻辑窗口层级、原生宿主关系和 C++ 对象所有权分别按[第 6 节](#tree)、[第 7 节](#layout)和[第 9 节](#lifetime)处理。

~~~text
应用作用域或业务容器
└── Mk::Window<Workbench> app         ← 引擎按 ID 和代次登记
    ├── Workbench                     ← app-> 访问业务成员
    │   ├── training / inference / download
    │   └── Mk::View<Workbench> window
    ├── 登记关联 → 引擎中的逻辑窗口状态、事件和队列
    └── UI 根                         ← app[] 与 window[] 从这里访问
        ├── training  → TaskPanel → 独立局部根与按钮
        ├── inference → TaskPanel → 独立局部根与按钮
        └── download  → TaskPanel → 独立局部根与按钮
~~~

每个顶层或浮动窗口有自己的 SDL 原生宿主和呈现目标。内嵌子窗口使用最近的原生宿主。UI 主线程生成不可变帧，Vulkan 渲染线程只消费帧和资源指令。后台服务通过 `Mk::Sender<M>` 投递值消息。

同一个窗口类型可直接构造多次。标题只用于显示，同名实例各有独立的业务对象、视图、控件树和连接。窗口从登记起保持地址稳定，禁止复制和移动。动态数量用 `std::vector<std::unique_ptr<WorkbenchWindow>>` 等稳定存储，容器移动指针不会移动窗口。`close()` 结束逻辑窗口，外层 C++ 对象由拥有者析构。

<a id="counter"></a>

## 2. 单窗口完整示例

把下面的代码保存为 `main.cpp`。按钮只服务于当前窗口，可以直接在 `init()` 中安装回调。需要多处复用一组操作时，见[多文件计数器](#modular-counter)和[任务面板](#task-example)。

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

struct Counter {
    static constexpr auto title = "计数器";

    CounterModel model;
    Mk::View<Counter> window;

    auto layout() {
        return CounterUI::layout();
    }

    void init() {
        using namespace Mk::ui;
        auto& buttons = window["buttons"_id];
        buttons["add"_id].onClick([this] { model.add(); refresh(); });
        buttons["sub"_id].onClick([this] { model.sub(); refresh(); });
        buttons["reset"_id].onClick([this] { model.reset(); refresh(); });
        refresh();
    }

    void refresh() {
        using namespace Mk::ui;
        window["value"_id].text = std::to_string(model.value);
    }
};

using CounterWindow = Mk::Window<Counter>;

int main() {
    CounterWindow counter;
    counter.show();
    return Mk::engine().run();
}
~~~

**【约定】** `CounterWindow counter;` 先构造业务成员，再由包装器消费一次布局描述、关联视图并调用可选的 `init()`。模型在有符号整数边界停止增减。`refresh()` 是业务方法，显式写入受控属性。显示、重绘和调整大小都沿用已有的按钮回调。

第二个计数器只需再声明 `CounterWindow other;` 并显示。入口可用 `other.setTitle("第二个计数器")` 改窗口标题，用 `other["title"_id].text` 修改客户区标签，用 `other->refresh()` 调用业务方法。含 `_id` 的代码需要引入 `Mk::ui` 的字面量运算符。

<a id="workspace"></a>

## 3. 工作台与子窗口

### 3.1 通过构造建立窗口层级

**【设计】** 下面是多窗口音频工作台的入口片段。各窗口类型均为 `Mk::Window<业务类型>` 的别名。工作台自己的根是工具栏，编辑器占中央剩余区域。独立监视器有自己的顶层身份。窗口的消息和按钮见[第 10 节](#messages)。[任务面板示例](#task-example)则演示同窗复用组件，两者是独立应用。

~~~cpp
int main() {
    AppWindow app;
    NavigationWindow nav(app, Mk::Embedded::left(240));
    EditorWindow editor(app, Mk::Embedded::fill());
    InspectorWindow inspector(app, Mk::Embedded::right(320));
    LogWindow log(app, Mk::Embedded::bottom(200));

    TrainingWindow training(app, Mk::Floating().size(800, 600).center());
    SettingsWindow settings(training, Mk::Floating().size(480, 360).center().modal());
    MonitorWindow monitor;

    app->openTraining = training.endpoint<Open>();
    training->openSettings = settings.endpoint<Open>();
    training->status = app.endpoint<SetStatus>();
    training->log = log.endpoint<AppendLog>();

    app.show();
    nav.show();
    editor.show();
    inspector.show();
    log.show();
    monitor.show();
    return Mk::engine().run();
}
~~~

父窗口先构造，子窗口随后通过父实例与放置参数完成登记。作用域结束时子对象先析构。训练窗和参数窗已完成初始化，初始隐藏。用户点击相应按钮后，目标在 UI 线程收到 `Open`，自行显示。重复打开采用[关闭时隐藏](#close)策略。窗口间只保存消息发送端。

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
| 关闭工作台时哪些实例结束 | 导航、编辑器、属性、日志、训练和参数窗都停止调度并解绑，监视器继续运行 | UI 树祖先关系 |
| 谁给属性窗口分配矩形 | 工作台预留右侧 320 个逻辑单位 | 内嵌位置和尺寸约束 |
| 谁生成属性面板的 GPU 帧 | 停靠时由工作台合成，浮动后由新宿主独立提交 | 当前承载方式 |
| 训练完成通知谁 | 工作台和日志各自收到一条消息 | 入口交给训练窗口的发送端 |
| 哪个窗口收到键盘输入 | 原生焦点窗口内当前获得焦点的逻辑窗口 | 输入路由、模态范围和焦点路径 |

点击工具栏的按钮打开训练窗口不会把训练窗口挂到按钮下。训练窗口向日志发送消息也不改变两者的父子关系。


<a id="builder"></a>

## 4. Builder、强类型视图、组件与分模块 UI

<a id="typed-view"></a>

### 4.1 最终布局决定控件类型

**【设计】** `layout()` 是普通无参成员函数，可以直接使用 `model`、`config` 等成员。`Mk::Window<T>` 在 `T` 已完整定义后推导 `decltype(std::declval<T&>().layout())`。组件存储同样从组件的 `layout()` 推导局部根。推导不执行布局。`Mk::View<T>` 在声明时只需知道所属类型，访问静态路径时才实例化依赖最终根类型的操作。

| 写法 | 含义 |
|---|---|
| `Mk::View<Workbench> window;` | 业务窗口的非拥有视图，框架关联本窗的根 |
| `Mk::View<TaskPanel> ui;` | 组件的非拥有视图，框架关联这一份组件的局部根 |
| `window["training"_id]` | 取得该位置稳定存储中的 `TaskPanel&` |
| `window["training"_id].ui["buttons"_id]["start"_id]` | 从窗口进入组件，再从组件局部根逐级访问按钮 |
| `window.root()`、`ui.root()` | 取得自身的根，路径中无需重复写根 ID |
| `window.setTitle(text)`、`window.show()`、`window.hide()` | 转发给所属窗口。组件的局部状态与窗口的显隐分开管理 |

**【约定】** `[]` 每次只走一级。编译器用父布局的子项类型和 ID 生成静态下标，保留真实引用及只读性。兄弟 ID 必须唯一，不同分支可同名。缺失 ID、越级路径、把按钮方法用在标签上，都在编译期诊断。动态列表项使用业务键。运行时只校验访问目标的有效性和代次，静态路径不查字符串表。

| 描述 | 结构和行为 |
|---|---|
| `column("body"_id).children(...)`、`row("buttons"_id).children(...)` | 按声明顺序保存子项，沿纵轴或横轴排列 |
| `overlay("layers"_id).children(...)` | 由底到顶提交，命中顺序相反 |
| `card("card"_id).child(content)` | 单子项容器，外边距和内边距分开生效 |
| `label("status"_id, "等待")`、`button("start"_id, "开始")` | 提供纯 UI 的初值，未绑定按钮仍处理悬停、按下和释放 |
| `component("training"_id, TaskPanel{"模型训练"})` | 在该位置创建独立组件，有自己的视图、子树和交互状态 |
| `.connect(training)` | 在该组件的视图可用后调用它的 `connect(training)` 一次，见[完整示例](#task-connected) |
| `.bind("progress"_id, model.progress)` | 在挂载前为目标控件确定资源类型和来源，见[资源绑定](#resources) |
| `pageBook("book"_id).pages(...)` | 从目录生成导航和页面实例 |

`margin`、`spacing`、`padding` 每次返回描述，重复赋值以最后一次为准。`-1.f` 使用主题值，`0.f` 明确清零。`children` 和 `child` 交付子描述。根描述只消费一次，具名描述按需用 `std::move` 移交。每次实际挂载都有独立的最终存储。测量、绘制、窗口显隐和宿主切换不重建描述。

### 4.2 页面自动装配

页簿使用 `page` 声明页面 ID、标题和内容，`pageGroup` 组织分组。每个窗口各自持有页面实例、活动页和导航状态。可复用页面也能使用 `component(...).connect(...)`。

~~~cpp
struct Gallery {
    static constexpr auto title = "控件画廊";
    Mk::View<Gallery> window;

    auto layout() {
        using namespace Mk::ui;
        return pageBook("book"_id).pages(
            page("intro"_id, "首页", label("welcome"_id, "欢迎")),
            pageGroup("tools"_id, "工具").pages(
                page("settings"_id, "设置", label("summary"_id, "设置内容"))
            )
        );
    }
};

using GalleryWindow = Mk::Window<Gallery>;
~~~

**【设计】** 框架按目录顺序展开叶子，建立选择映射、导航和绘制入口。内容就位后完成外框装配。当前选择越界时调整至有效范围，空目录显示空页。仅向当前页提交绘制，其他页保留状态。动态增删在同一挂载事务内更新映射，重新显示不重复注册。卸载时先断开回调和订阅，再解除借用。

<a id="mount-layout"></a>

### 4.3 一个根可以是控件、布局或组件

<a id="mount-widget"></a>

#### 单控件窗口

`layout()` 可以直接返回一个按钮。视图用 `root()` 访问按钮本身。

~~~cpp
struct Notice {
    static constexpr auto title = "提示";
    Mk::View<Notice> window;

    auto layout() {
        using namespace Mk::ui;
        return button("dismiss"_id, "知道了");
    }

    void init() {
        window.root().onClick([this] { window.close(); });
    }
};

using NoticeWindow = Mk::Window<Notice>;
~~~

#### 混排工具栏、内容和状态栏

把多个布局和普通控件放入同一根。工具栏和正文可以分别移到自己的模块，整个窗口始终通过一个 `window` 访问。

~~~cpp
struct Editor {
    static constexpr auto title = "编辑器";
    Mk::View<Editor> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(12).spacing(8).children(
            row("toolbar"_id).children(button("save"_id, "保存")),
            column("content"_id).children(label("name"_id, "项目一")),
            label("status"_id, "就绪")
        );
    }

    void init() {
        using namespace Mk::ui;
        window["toolbar"_id]["save"_id].onClick([this] {
            window["status"_id].text = "已请求保存";
        });
    }

    void rename(std::string name) {
        using namespace Mk::ui;
        window["content"_id]["name"_id].text = std::move(name);
    }
};

using EditorWindow = Mk::Window<Editor>;
~~~

#### 复用预览区域

内容变化时更新现有控件。通过容器显隐保留交互状态。确实需要增删对象时，在动态容器内管理位置和代次，见[第 9.2 节](#layout-changes)。

~~~cpp
struct Preview {
    Mk::View<Preview> ui;

    auto layout() {
        using namespace Mk::ui;
        return row("preview"_id).children(
            label("name"_id, "预览"),
            button("dismiss"_id, "收起")
        );
    }

    void init() {
        using namespace Mk::ui;
        ui["dismiss"_id].onClick([this] { ui.root().visible = false; });
    }

    void display(std::string name) {
        using namespace Mk::ui;
        ui["name"_id].text = std::move(name);
        ui.root().visible = true;
    }
};
~~~

在父布局写 `component("preview"_id, Preview{})`，在父窗口成员函数中写 `window["preview"_id].display("新项目")`。这里仅收起组件。独立关闭、停靠或浮动的界面使用[子窗口](#workspace)。

<a id="modular-ui"></a>

### 4.4 一个窗口分模块编写 UI

**【约定】** 从用户能辨认的区域拆分文件。父布局只负责排列，区域模块负责自身内容。文件边界不会增加控件、边距或一层 ID。导出的 `auto layout()` 和泛型 `connect` 必须带有供导入方推导和实例化的定义。

| 要复用什么 | 选择 | 例子 |
|---|---|---|
| 一段静态结构 | 命名空间中的 `layout()`，父布局直接消费其结果 | 标题、按钮行 |
| 同一行中一组连续兄弟控件 | `fragment(...)` 放入 `children(...)`，在编译期展开 | 文件操作与编辑操作分文件，最终共用一个工具栏 |
| 布局、事件和独立状态 | 普通组件 `C`，外层写 `component(id, C{...}).connect(job)` | 一个工作台复用三份任务面板 |
| 同一界面的多份实例 | 分别构造同类型的 `Mk::Window<T>` | 两扇编辑器，各自持有项目数据 |
| 独立焦点、停靠、浮动和关闭 | 明确指定父窗口和承载方式 | [属性检查器](#workspace) |

**拆分一组兄弟控件。** 下面两个命名空间可放进不同模块。片段没有 ID、布局参数、独立视图或运行时节点。按声明顺序展开嵌套片段后再检查同级 ID。单根返回值和 `child(...)` 需要一个实际节点。

~~~cpp
namespace FileButtons {
    auto layout() {
        using namespace Mk::ui;
        return fragment(button("open"_id, "打开"), button("save"_id, "保存"));
    }
}

namespace EditButtons {
    auto layout() {
        using namespace Mk::ui;
        return fragment(button("undo"_id, "撤销"), button("redo"_id, "重做"));
    }
}

struct Toolbar {
    Mk::View<Toolbar> ui;

    auto layout() {
        using namespace Mk::ui;
        return row("bar"_id).spacing(8).children(
            FileButtons::layout(), EditButtons::layout()
        );
    }

    void connect(auto& actions) {
        using namespace Mk::ui;
        ui["open"_id].onClick([&actions] { actions.open(); });
        ui["save"_id].onClick([&actions] { actions.save(); });
        ui["undo"_id].onClick([&actions] { actions.undo(); });
        ui["redo"_id].onClick([&actions] { actions.redo(); });
    }
};
~~~

`ui["save"_id]` 仍为直接子项。深层静态树也可用 `window.find("save"_id)` 查找当前根下唯一的静态后代。编译期展开路径，缺失或多处匹配时报错。查找限于当前视图的静态布局，遇到组件先取组件再进入其 `ui`，动态列表用业务键。优先使用简短、明确的 `[]` 路径。

<a id="modular-counter"></a>

#### 分模块计数器

下面是[单文件计数器](#counter)的多文件写法。标题区和按钮区由各自模块返回布局。`CounterPanel` 负责点击和格式化，窗口只连接模型。各代码块的标题是模块文件名，组成独立的计数器目标。

**`counter_model.cppm`**

~~~cpp
export module counter.model;
import std;

export struct CounterModel {
    std::int64_t value{};

    void add() {
        if (value < std::numeric_limits<std::int64_t>::max()) ++value;
    }

    void sub() {
        if (value > std::numeric_limits<std::int64_t>::min()) --value;
    }

    void reset() { value = 0; }
};
~~~

**`ui/header.cppm`**

~~~cpp
export module counter.header;
import std;
import mkui;

export namespace CounterHeader {
    auto layout() {
        using namespace Mk::ui;
        return column("header"_id).margin(0).spacing(8).children(
            label("title"_id, "计数器"),
            label("value"_id, "0")
        );
    }
}
~~~

**`ui/buttons.cppm`**

~~~cpp
export module counter.buttons;
import std;
import mkui;

export namespace CounterButtons {
    auto layout() {
        using namespace Mk::ui;
        return row("buttons"_id).margin(0).spacing(8).children(
            button("add"_id, "增加"),
            button("sub"_id, "减少"),
            button("reset"_id, "重置")
        );
    }
}
~~~

**`counter_panel.cppm`**

~~~cpp
export module counter.panel;
import std;
import mkui;
import counter.header;
import counter.buttons;

export struct CounterPanel {
    Mk::View<CounterPanel> ui;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(12).children(
            CounterHeader::layout(), CounterButtons::layout()
        );
    }

    void connect(auto& model);
    void refresh(const auto& model);
};

void CounterPanel::connect(auto& model) {
    using namespace Mk::ui;
    auto& buttons = ui["buttons"_id];
    buttons["add"_id].onClick([this, &model] { model.add(); refresh(model); });
    buttons["sub"_id].onClick([this, &model] { model.sub(); refresh(model); });
    buttons["reset"_id].onClick([this, &model] { model.reset(); refresh(model); });
    refresh(model);
}

void CounterPanel::refresh(const auto& model) {
    using namespace Mk::ui;
    ui["header"_id]["value"_id].text = std::to_string(model.value);
}
~~~

**`counter_window.cppm`**

~~~cpp
export module counter.window;
import std;
import mkui;
import counter.model;
import counter.panel;

export struct Counter {
    static constexpr auto title = "计数器";
    CounterModel model;
    Mk::View<Counter> window;

    auto layout() {
        using namespace Mk::ui;
        return component("counter"_id, CounterPanel{}).connect(model);
    }
};

export using CounterWindow = Mk::Window<Counter>;
~~~

**`main.cpp`**

~~~cpp
import mkui;
import counter.window;

int main() {
    CounterWindow counter;
    counter.show();
    return Mk::engine().run();
}
~~~

**`CMakeLists.txt`**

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
        ui/header.cppm
        ui/buttons.cppm
        counter_panel.cppm
        counter_window.cppm
)
set_target_properties(counter PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_compile_options(counter PRIVATE /utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
target_link_libraries(counter PRIVATE Mk::mkui)
~~~

此例窗口的根就是组件。窗口可用 `window.root().ui["header"_id]["value"_id]` 访问标签。点击「增加」只更新这一实例的模型和显示，显示隐藏期间不重新连接。

<a id="task-example"></a>

### 4.5 完整示例，同一个任务面板先写纯 UI，再连接三个业务对象

目标是把同一个 `TaskPanel` 放到三个位置，分别显示训练、推理和下载。两个版本的界面结构、标题、控件 ID 和启动方式完全相同。纯 UI 版只看布局。业务版点击某个面板的「开始」时，只有它连接的作业运行。

| 组件 ID | 标题 | 业务版连接 | 点击开始后的模拟结果 |
|---|---|---|---|
| `training` | 模型训练 | `.connect(training)` | 第 40 轮，共 100 轮，40% |
| `inference` | 模型推理 | `.connect(inference)` | 已处理 2 项，共 10 项，20% |
| `download` | 模型下载 | `.connect(download)` | 800 MB / 1000 MB，80% |

**文件清单**　下面给出两个目标的全部文件。共用文件只列一次，`pure/` 和 `connected/` 中的同名文件是各自完整的模块，分别编入不同目标。业务版也可以单独使用，不依赖纯 UI 版的模块。

~~~text
workbench/
├── CMakeLists.txt
├── main.cpp
├── ui/
│   ├── task_buttons.cppm
│   └── task_layout.cppm
├── pure/
│   ├── task_panel.cppm
│   └── workbench.cppm
├── connected/
│   ├── task_panel.cppm
│   └── workbench.cppm
└── jobs/
    ├── task_state.cppm
    ├── training_job.cppm
    ├── inference_job.cppm
    └── download_job.cppm
~~~

#### 共用入口和布局

**`main.cpp`**

~~~cpp
import mkui;
import workbench;

int main() {
    WorkbenchWindow app;
    app.show();
    return Mk::engine().run();
}
~~~

**`ui/task_buttons.cppm`**

~~~cpp
export module task.buttons;
import std;
import mkui;

export namespace TaskButtons {
    auto layout() {
        using namespace Mk::ui;
        return row("buttons"_id).margin(0).spacing(8).children(
            button("start"_id, "开始"),
            button("pause"_id, "暂停"),
            button("reset"_id, "重置")
        );
    }
}
~~~

**`ui/task_layout.cppm`**

~~~cpp
export module task.layout;
import std;
import mkui;
import task.buttons;

export namespace TaskUI {
    auto layout(const std::string& title) {
        using namespace Mk::ui;
        return column("root"_id).margin(12).spacing(8).children(
            label("title"_id, title),
            label("status"_id, "等待开始"),
            progressBar("progress"_id),
            TaskButtons::layout()
        );
    }
}
~~~

<a id="task-pure"></a>

#### A. 纯 UI 版

**`pure/task_panel.cppm`**

~~~cpp
export module task.panel;
import std;
import mkui;
import task.layout;

export struct TaskPanel {
    std::string title;
    Mk::View<TaskPanel> ui{};

    auto layout() {
        return TaskUI::layout(title);
    }
};
~~~

**`pure/workbench.cppm`**

~~~cpp
export module workbench;
import std;
import mkui;
import task.panel;

export struct Workbench {
    static constexpr auto title = "任务管理";
    Mk::View<Workbench> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(16).children(
            component("training"_id, TaskPanel{"模型训练"}),
            component("inference"_id, TaskPanel{"模型推理"}),
            component("download"_id, TaskPanel{"模型下载"})
        );
    }
};

export using WorkbenchWindow = Mk::Window<Workbench>;
~~~

此目标不导入任何作业模块。初始显示三个不同标题、三条「等待开始」、三个零值进度条及三组按钮。按钮具备自身的交互反馈，点击不会改业务状态。组件不需要提供空的 `init()` 或 `connect()`。

<a id="task-connected"></a>

#### B. 带数据和业务的版本

作业各自拥有状态。三个 `start()` 分别输出不同的业务参数，并产生一条固定的模拟进度。暂停保留进度，重置清除相应计数。示例不访问模型文件、启动计算服务或发起网络请求。生产环境把耗时操作交给后台，按[第 10 节](#messages)在 UI 线程更新相应作业及面板。

**`jobs/task_state.cppm`**

~~~cpp
export module task.state;
import std;

export struct TaskState {
    std::string status = "等待开始";
    float progress = 0.0f;
    bool running = false;

    void reset() {
        status = "等待开始";
        progress = 0.0f;
        running = false;
    }
};
~~~

**`jobs/training_job.cppm`**

~~~cpp
export module training.job;
import std;
export import task.state;

export struct TrainingJob {
    TaskState state;
    static constexpr int epochs = 100;
    int currentEpoch = 0;
    float learningRate = 0.001f;

    void start() {
        state.running = true;
        std::println("启动模型训练，轮数={}，学习率={}", epochs, learningRate);
        update(40);
    }

    void update(int epoch) {
        currentEpoch = std::clamp(epoch, 0, epochs);
        state.progress = static_cast<float>(currentEpoch) / epochs;
        state.status = std::format("正在训练 · 第 {} 轮，共 {} 轮", currentEpoch, epochs);
    }

    void pause() {
        state.running = false;
        state.status = "训练已暂停";
    }

    void reset() {
        currentEpoch = 0;
        state.reset();
    }
};
~~~

**`jobs/inference_job.cppm`**

~~~cpp
export module inference.job;
import std;
export import task.state;

export struct InferenceJob {
    TaskState state;
    std::string modelPath = "model.onnx";
    std::string inputFile = "input.wav";
    static constexpr int total = 10;
    int completed = 0;

    void start() {
        state.running = true;
        std::println("启动模型推理，模型={}，输入={}", modelPath, inputFile);
        update(2);
    }

    void update(int count) {
        completed = std::clamp(count, 0, total);
        state.progress = static_cast<float>(completed) / total;
        state.status = std::format("正在推理 · {}/{}", completed, total);
    }

    void pause() {
        state.running = false;
        state.status = "推理已暂停";
    }

    void reset() {
        completed = 0;
        state.reset();
    }
};
~~~

**`jobs/download_job.cppm`**

~~~cpp
export module download.job;
import std;
export import task.state;

export struct DownloadJob {
    TaskState state;
    std::string filename = "model.bin";
    static constexpr int totalMB = 1000;
    int downloadedMB = 0;

    void start() {
        state.running = true;
        std::println("启动文件下载，文件={}", filename);
        update(800);
    }

    void update(int sizeMB) {
        downloadedMB = std::clamp(sizeMB, 0, totalMB);
        state.progress = static_cast<float>(downloadedMB) / totalMB;
        state.status = std::format("正在下载 · {} MB / {} MB", downloadedMB, totalMB);
    }

    void pause() {
        state.running = false;
        state.status = "下载已暂停";
    }

    void reset() {
        downloadedMB = 0;
        state.reset();
    }
};
~~~

**`connected/task_panel.cppm`**

保留纯 UI 版的成员和 `layout()`，只增加 `connect` 与 `refresh`。编译器依据每个实参的类型检查 `state`、`start()`、`pause()`、`reset()` 和状态字段。面板无须导入任何作业模块。

~~~cpp
export module task.panel;
import std;
import mkui;
import task.layout;

export struct TaskPanel {
    std::string title;
    Mk::View<TaskPanel> ui{};

    auto layout() {
        return TaskUI::layout(title);
    }

    void connect(auto& job) {
        using namespace Mk::ui;
        auto& buttons = ui["buttons"_id];

        buttons["start"_id].onClick([this, &job] {
            job.start();
            refresh(job.state);
        });

        buttons["pause"_id].onClick([this, &job] {
            job.pause();
            refresh(job.state);
        });

        buttons["reset"_id].onClick([this, &job] {
            job.reset();
            refresh(job.state);
        });

        refresh(job.state);
    }

    void refresh(const auto& state) {
        using namespace Mk::ui;
        ui["status"_id].text = state.status;
        ui["progress"_id].value = state.progress;

        auto& buttons = ui["buttons"_id];
        buttons["start"_id].enabled = !state.running;
        buttons["pause"_id].enabled = state.running;
        buttons["reset"_id].enabled = state.running || state.progress > 0.0f;
    }
};
~~~

**`connected/workbench.cppm`**

~~~cpp
export module workbench;
import std;
import mkui;
import task.panel;
import training.job;
import inference.job;
import download.job;

export struct Workbench {
    static constexpr auto title = "任务管理";

    TrainingJob training;
    InferenceJob inference;
    DownloadJob download;

    Mk::View<Workbench> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(16).children(
            component("training"_id, TaskPanel{"模型训练"})
                .connect(training),

            component("inference"_id, TaskPanel{"模型推理"})
                .connect(inference),

            component("download"_id, TaskPanel{"模型下载"})
                .connect(download)
        );
    }
};

export using WorkbenchWindow = Mk::Window<Workbench>;
~~~

两个版本都使用[本节开头](#task-example)的 `main.cpp`。`Workbench` 无需 `init()`。组件持有自己的按钮和回调，窗口持有三份作业，回调捕获的 `this` 是当前面板的最终地址，`&job` 指向该面板连接的业务成员。

**`CMakeLists.txt`**

两个程序共享入口。把 `ui/` 中的两个布局模块放入同一个静态库，再为两个版本各建一份模块库。业务版单独链接作业模块。每个入口只能看到一份 `task.panel` 和一份 `workbench`。以下是独立复制 `workbench/` 后需要的构建内容，仓库中的 [CMakeLists.txt](../examples/workbench/CMakeLists.txt) 还负责上层工程的目标前缀和智能提示。

~~~cmake
cmake_minimum_required(VERSION 4.5)
project(workbench LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
find_package(mkui CONFIG REQUIRED)

add_library(workbench_ui STATIC)
target_sources(workbench_ui PUBLIC FILE_SET CXX_MODULES FILES
    ui/task_buttons.cppm ui/task_layout.cppm)
target_link_libraries(workbench_ui PUBLIC Mk::mkui)

function(add_workbench variant)
    set(target "workbench_${variant}")
    add_library(${target}_modules STATIC)
    target_sources(${target}_modules PUBLIC FILE_SET CXX_MODULES FILES
        ${variant}/task_panel.cppm ${variant}/workbench.cppm ${ARGN})
    target_link_libraries(${target}_modules PUBLIC workbench_ui)
    add_executable(${target} main.cpp)
    target_link_libraries(${target} PRIVATE ${target}_modules)
endfunction()

add_workbench(pure)
add_workbench(connected
    jobs/task_state.cppm
    jobs/training_job.cppm
    jobs/inference_job.cppm
    jobs/download_job.cppm)
~~~

<a id="task-comparison"></a>

#### 两个目标的行为对照

| 观察点 | `workbench_pure` | `workbench_connected` |
|---|---|---|
| 共用文件 | `main.cpp` 和 `ui/` 中两个布局模块 | 完全相同 |
| 组件定义 | 标题、局部视图和布局 | 原有定义加 `connect`、`refresh`，保留同一个组件类型 |
| 窗口装配 | 三个 `component` | 同位置多三个作业成员和三处 `.connect(...)` |
| 初始化 | 构造三份 UI，各自显示默认值 | 逐实例执行连接和初次刷新，开始可用，暂停和重置禁用 |
| 点击「开始」 | 按钮正常反馈，无作业调用 | 只执行本实例的 `job.start()`，开始禁用，暂停与重置可用 |
| 暂停、再开始 | 显示不变 | 暂停保留进度并允许再次开始。模拟作业再次开始时返回同一条固定进度 |
| 重置 | 默认值不变 | 只清除选定作业的计数和显示，恢复初始按钮状态 |
| 隐藏再显示 | 保留三个实例 | 同一组连接继续生效，每次点击只调用一次 |

~~~text
training  → buttons/start → TrainingJob::start()  → 第一个面板 refresh(training.state)
inference → buttons/start → InferenceJob::start() → 第二个面板 refresh(inference.state)
download  → buttons/start → DownloadJob::start()  → 第三个面板 refresh(download.state)
~~~

**【边界】** 外部进度到达时，在 UI 线程先更新业务对象，再刷新匹配的组件。例如工作台成员函数中执行 `training.update(65)`，接着调用 `window["training"_id].refresh(training.state)`。连接只安装一次，数据更新不重复连接。接入第四种作业时，增加作业模块、一个成员和一处 `component(...).connect(...)`，公用面板与入口保持不变。

<a id="modular-workbench"></a>

### 4.6 大型工作台怎样继续拆分

当窗口同时包含标题栏、工具栏、侧栏、时间线等区域时，先按独立窗口划分目录，再按区域拆分组件。下例展示固定在主窗口内的编辑区，独立浮动的面板使用[第 3 节](#workspace)的构造方式。

~~~text
gui/
├── main.cpp
├── app/
│   ├── studio.cppm                组合布局，声明每个实例连接的业务对象
│   ├── project.cppm               项目状态与操作
│   ├── ui/
│   │   ├── titlebar.cppm          标题布局
│   │   └── statusbar.cppm         状态布局
│   └── components/
│       ├── toolbar.cppm           工具栏和快捷操作
│       ├── sidebar.cppm           文件树和选中状态
│       ├── workspace.cppm         波形与时间线
│       └── inspector.cppm         属性编辑
├── training/
├── settings/
└── messages/
~~~

下面是 `studio.cppm` 中的窗口定义片段。`Project` 提供各组件所需的动作和编辑数据。组件只导入自己的直接依赖。

~~~cpp
struct Studio {
    static constexpr auto title = "声音工作台";
    Project project;
    Mk::View<Studio> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(0).spacing(0).children(
            TitleBar::layout(),
            component("toolbar"_id, Toolbar{}).connect(project),
            row("body"_id).margin(0).spacing(8).children(
                component("sidebar"_id, SideBar{}).connect(project),
                component("workspace"_id, Workspace{}).connect(project, project.audio),
                component("inspector"_id, Inspector{}).connect(project.selection)
            ),
            StatusBar::layout()
        );
    }

    void showSidebar(bool visible) {
        using namespace Mk::ui;
        window["body"_id]["sidebar"_id].ui.root().visible = visible;
    }
};

using StudioWindow = Mk::Window<Studio>;
~~~

一个共享项目可以连接多个组件。各自的按钮只接一次。状态变更由应用明确刷新相关区域，或通过本窗事件总线通知多方。`Workspace::connect(auto& project, auto& audio)` 按实参顺序接收两个对象。时间线和播放器的路径保留在 `Workspace` 内部。需要独立关闭或切换宿主时，把同一组件放进独立子窗口的 `layout()`，同一实例始终只有一个父节点。

<a id="api"></a>

## 5. API 与使用约定

### 5.1 窗口与视图

以下 `AppWindow` 指 `Mk::Window<App>`，`app` 是拥有窗口的 C++ 对象，`window` 是 `App` 内的 `Mk::View<App>`，`ui` 是组件局部视图。

| 入口 | 语义 |
|---|---|
| `Mk::engine()` | UI 主线程首次取得全局引擎。窗口构造会自动取得同一引擎 |
| `AppWindow app;` | 构造业务成员、挂载、注册，初始隐藏。标题取自 `App::title` |
| `AppWindow app(args...);` | 业务构造参数完美转发给 `App`。构造函数只准备业务对象，不操作尚未关联的视图 |
| `InspectorWindow inspector(app, Mk::Embedded::right(320));` | 以父实例和放置方式确定从属关系，额外参数转发给检查器业务类型 |
| `app.show()`、`app.hide()`、`app.close()` | 显示、隐藏、发起关闭决策。窗口内可从 `window` 调用。关闭后不能重新显示 |
| `app["id"_id]`、`app->method()` | 前者访问根的直接子项，后者访问业务对象。业务成员函数可以直接通过 `window[]` 操作控件 |
| `window.root()`、`ui.root()` | 取得该视图的实际根，单控件也可作为根 |
| `window.valid()`、`ui.valid()` | 是否仍能在 UI 线程访问这一份挂载。视图不持有业务对象或控件树 |
| `app.id()`、`window.id()` | 同一窗口的稳定 ID，包含注册槽与代次 |
| `window.parentId()`、`childrenIds()`、`rootId()`、`isRoot()` | 查询逻辑窗口层级。独立顶层窗口没有父 ID |
| `Mk::engine().find<App>(id)` | 当前 UI 调用内借用已发布的业务对象，窗口不存在、类型不符、代次错误或关闭中返回空 |
| `window.setTitle(text)` | 更新逻辑标题，浮动时同步原生标题，内嵌时更新面板标题。身份和持久化键不变 |
| `inspector.floatOut()`、`inspector.dock(Mk::Embedded::right(320))` | 请求更换承载方式，在安全边界切换，见[第 8 节](#docking) |
| `window.setLayout(strategy)`、`setPadding(insets)`、`contentRect()` | 选择窗口内容区的排列策略、设置边距、读取已完成布局的内容矩形 |
| `window.events()` | 本逻辑窗口的同步事件总线。订阅者持有 RAII 令牌 |
| `app.endpoint<M>()` | 在 UI 线程创建 `Mk::Sender<M>`，编译期检查业务对象可接收 `onMessage(M)` |
| `window.setFrameLimit(hz)`、`window.requestFrame()` | 设置更新上限或请求下一帧。内嵌窗口汇总到宿主 |
| `Mk::engine().run()`、`Mk::engine().quit()` | 运行唯一主循环或发起有序退出。禁止嵌套主循环 |

**【约定】** 创建、访问、订阅、切换宿主、解绑和析构窗口都在 UI 线程完成。允许跨线程复制 `Sender<M>` 和 ID 值，后台不得据此查找 UI 对象。跨回调重新取得有效对象。`window.onShow(fn)`、`onHide(fn)`、`onResize(fn)` 在对应状态实际变化时通知，`onCloseRequest(fn)` 在关闭前作出决策。

### 5.2 组件与资源

| 接口 | 接收对象与时机 | 类型与寿命 |
|---|---|---|
| `layout()` | 框架在本次挂载中调用一次，返回 Builder 描述 | 无参成员可读业务数据，不读取未关联的自身视图 |
| `component(id, C{...})` | 把一个组件放入父布局的指定位置 | 位置 ID 属于父布局，局部根属于此组件。最终对象独立，挂载后禁止移动 |
| `.connect(job, ...)` | 组件描述记录连接参数，局部树可用后由框架调用 `C::connect(job, ...)` | 模板推导每个左值的类型及只读性，参数按传入顺序借用 |
| `.bind(id, resource, ...)` | 在完成布局描述后为目标控件指定绘制资源 | 最终控件类型包含资源类型，运行时只存借用指针。见[第 9.4 节](#resources) |
| `init()` | 组件或窗口的可选成员，仅调用当前类型提供的无参实现 | 每次新挂载一次，业务无需另行调用或提供空实现 |
| `button.onClick(fn)` | 设置该按钮唯一的主点击动作 | 再次设置替换已有动作。同一按钮只选一个安装位置 |
| `refresh(state)` | 示例里的普通应用方法，显式写入受控属性 | 不参与框架调度。普通赋值和业务动作不会隐式触发此方法 |
| `node.invalidate()`、`node.rebind(other)` | 外部字段变化后显式通知失效，或在安全边界更换同类型资源 | 换绑触发失效。`requestFrame()` 只安排帧，不能替代数据变化通知 |
| `node.weak()`、`weak.get()` | 取得不延长节点寿命的引用，按使用时的身份和代次取回目标 | 已失效时返回空，取得的指针只在本次 UI 调用内使用 |

**【边界】** 组件没有声明连接时不要求提供 `connect`。同一组件位置最多声明一次连接，多个依赖写成 `.connect(job, config, service)`。实参个数或类型不匹配必须给出编译期诊断。资源绑定与组件连接可以共存，避免给同一显示字段设置两个数据来源。

<a id="tree"></a>

## 6. 统一 UI 树与数据结构

### 6.1 所有权与层级

**【设计】** 引擎是逻辑根。每个已挂载的非引擎节点恰有一个直接父节点。窗口根可以是控件、布局、组件或页簿，窗口下面还可以有多个子窗口。子窗口的逻辑父节点固定为构造时传入的父窗口。浮动、停靠、页签合并和调整分隔条只改变呈现位置。

| 访问起点 | 子节点来源 | C++ 所有者 |
|---|---|---|
| Engine | 已发布的顶层窗口 | 应用作用域或持有窗口的业务容器，引擎持有平台状态和投递队列 |
| `Mk::Window<T>` | 自身根和从属窗口记录 | 包装器拥有业务对象，引擎登记项持有窗口状态和唯一根。子窗口由创建它的作用域或容器持有 |
| 静态容器 | 按声明顺序内嵌的子项或单个内容项 | 父容器随根一起释放 |
| 动态容器 | 稳定存储内的有效槽和顺序链接 | 动态容器 |
| 组件位置 | 最终组件实例及其 `layout()` 生成的局部根 | 组件存储单元持有二者，局部视图仅借用 |
| 业务对象 | `.bind` 和 `.connect` 指向的成员 | 声明成员的业务对象。组件连接不改变资源所有权 |

注册表保存身份、代次、可访问状态和非拥有定位信息。父节点中的从属记录与子节点的反向关联组成一条逻辑边。宿主关系和绘制快照从这棵树生成。窗口间发送消息不改变树，也不产生强引用环。

**【约定】** 检查器区分 `Engine`、`Window`、`Layout` 和 `Widget`。含局部根的组件按布局节点访问。`node.parent()` 返回直接父节点，`node.window()` 取得包含自身在内最近的逻辑窗口，`node.rootWindow()` 取得顶层窗口祖先。`node.visitChildren(visitor)` 只枚举直接子项。没有对应节点时返回空视图。普通节点视图只在遍历期间使用，跨回调保存节点弱引用。工作台的 `play` 按钮以 `timeline` 为直接父节点，所属窗口为 `Editor`，顶层为 `App`，拖出后这三者保持不变。

每个节点只公开一条子节点枚举路径。静态元组、单子项、组件局部根和页簿目录各自负责暴露直接子项。自定义 `visitChildren(visitor)` 每个直接子项只交付一次。已通过组件根访问的内容不会再从视图或页面外框重复进入。树遍历服务于装配、布局、检查和解绑。业务对象的成员函数通过类型信息和显式描述确定，不逐帧扫描。

### 6.2 静态对象、动态索引和窗口身份

**【设计】** 窗口和组件使用同一套 `Mk::View<T>`。视图关联稳定的本实例记录和代次，记录定位到局部根与所属窗口。视图不复制控件、不分配 UI 节点。组件即使类型完全相同，也各自关联不同的记录。

~~~text
Mk::Window<Workbench>
├── Workbench.window  ──→ 本窗根
├── Workbench.training ← 按钮回调只借用这份作业
└── root
    ├── training  → TaskPanel A.ui → A.root → buttons → start
    ├── inference → TaskPanel B.ui → B.root → buttons → start
    └── download  → TaskPanel C.ui → C.root → buttons → start
~~~

**【约定】** `Mk::View<T>` 自身的大小不依赖 `T::layout()` 的返回类型。访问路径所需的类型操作推迟到 `T` 可完整使用时实例化，避免与业务结构体形成递归存储。进入根先验证身份和代次，后续静态路径直接取固定下标。组件有独立局部根，节点归属仍指向包含它的窗口。视图失效检查不得读取已释放的存储。

静态子项内嵌在各级布局中。兄弟 ID 只参与编译期选路。每个挂载的控件用自己的 `Chrome` 记录所属窗口、直接父节点、首子项和下一兄弟。根地址保持稳定，读取指定子项无需遍历其他控件。

| 结构 | 核心字段 | 访问约定 |
|---|---|---|
| `WindowId` | 32 位 `slot` 和 64 位 `generation` | 在当前引擎中定位一扇逻辑窗口 |
| `NodeId` | 32 位 `slot` 和 64 位 `generation` | 只对所属动态容器有效，跨容器还需记录窗口和容器身份 |
| `DynamicIndex::Slot` | 元素地址、代次、前后相邻槽的下标 | 已知槽时校验和断链为常数时间。表扩容时动态控件本体保持原地址 |
| `TreeBinding` | 每个需要清理的节点及其解绑操作 | 装配时记录，按逆序释放。失败时也只撤销已完成的操作 |
| `Mk::View<T>` | 所属窗口地址和根的弱引用 | 先检查根，再访问所属窗口。窗口和面板的视图不延长控件树的寿命 |

空闲动态槽通过索引链接。卸载先撤销有效性，再把可复用的槽放回空闲链。下一次分配时增加代次，代次耗尽的槽退出复用。动态容器枚举 k 个子节点为 O(k)，解绑 n 个节点为 O(n)。这些成本不包括业务回调和控件内部资源的析构。

**【约定】** 平台窗口 ID、控件路径、业务主键和持久化键分别使用。挂载后禁止移动捕获自身地址的业务对象。通用节点视图仅供 UI 线程短期读取，异步消费者接收独立的值快照。

### 6.3 遍历范围和内存

**【约定】** 结构检查可从引擎走到所有节点。挂载与解绑按逻辑窗口分段，各窗口只处理自身根及其组件。布局遇到内嵌窗口时分配矩形并进入其局部布局，遇到浮动子窗口时跳过，由对应宿主独立生成帧。关闭遍历涵盖全部后代窗口，包括隐藏和浮动的窗口。

**【设计】** 高频数据保存可见性、交互状态、尺寸提示、已分配矩形、脏位和版本。对齐覆盖、额外样式、动态可见性谓词和几何缓存按需创建。父关系使用轻量的非拥有链接，记录父节点时不申请整块低频数据。进入逻辑窗口时确定所属窗口 ID，进入浮动窗口时同时切换原生宿主。禁止用无类型父地址强转取窗口。

**【边界】** 动态子项按稳定槽和代次验证，绘制顺序使用可复用的连续索引序列。未发生结构变化时复用顺序。回调移除节点使本帧记录立即失效，实际回收推迟到没有读者时。禁止绘制每项前从头扫描所有子项。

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

<a id="layout-r12"></a>

#### 按分栏实际宽度选择详情密度

`Preferred` 默认允许沿主轴收缩到 0，`hint` 表示自然尺寸。若外层纵排压低操作行，内层横排的按钮也会变矮，`mainAxisDeficit() == 0` 只说明可缩容量足够。对必须保留高度的操作行明确指定 `minHEm`、`fixedH` 或不可缩策略。所有硬下限仍放不下时，应用需选择滚动或精简内容。

`responsiveSplit` 先定方向和矩形。它返回的 `secondHint` 反映调用时的显隐和尺寸。此后要比较其他密度，可使用 `LayoutCandidate` 在同一个分配宽度上试算。下面假设 `info`、`wave` 位于 `detail` 的内容列 `fields` 中。

~~~cpp
using namespace Mk::wg2;
auto split = responsiveSplit(bounds, list, detail, options);
LayoutCandidate full, compact;
full.setVisible(info, true);
full.setLength(fields.spacing, 12);
full.updateSizeOverrides(wave, [](auto& s) { s.fixedHEm = 7; });
compact.setVisible(info, false);
compact.setLength(fields.spacing, 6);
compact.updateSizeOverrides(wave, [](auto& s) {
    s.fixedH = s.fixedHEm = -1;
    s.minHEm = 1.5f;
    s.prefHEm = 4;
    s.maxHEm = 7;
    s.shrinkPriority = 1;
});
auto minimum = compact;
minimum.updateSizeOverrides(wave, [](auto& s) { s.fixedHEm = s.minHEm; });

const auto fits = [&](const LayoutCandidate& plan) {
    return plan.measureAtWidth(detail, split.second.w).h <= split.second.h;
};
if (fits(full)) full.apply();
else if (fits(minimum)) compact.apply();
else minimum.apply();  // 选择最小方案，仍不足时由外层滚动区承接
layout(list, split.first);
layout(detail, split.second);
~~~

- `measureAtWidth(widget, width)` 返回当前内容的自然 `Size`。宽度须为非负有限值，传入真实分配宽度。测量卡片会包含卡片内外边距。子控件尺寸覆盖由其父容器计算，根本身的外部轨道约束仍由调用它的父级处理。
- 方案保存节点、属性的借用地址。先完成挂载，再建立方案。静态树可重复使用方案，移动、替换或卸载节点前应丢弃对应方案。显隐有 `visibleFn` 控制的节点不能再由方案控制显隐。
- `setLength` 支持 `Property<float, Dirty::MeasureLayout>`，例如容器的间距、边距和卡片内边距。每个候选都应明确写出随密度变化的字段，省略的字段沿用当前值。
- 试算绕过正式布局的尺寸缓存，不提交图元、不改真实显隐、不释放焦点、不向帧诊断写入候选尺寸。自定义 `hint` 和可见性回调须无副作用，并通过 `shown()` 和属性读取候选值。在本帧进行试算前更新影响测量的业务数据。最终只对选中的方案调用一次 `apply()`，实际隐藏的子树会正常释放输入。
- `setSizeOverrides` 整体替换尺寸和诊断设置。对已有样式，可用 `setFixedWidth(button, 120)`、`setFixedHeight(button, 36)`、`setRequireFullText(button)` 独立更新。单轴像素设置会清除同轴的固定 em 值。多项更新可用 `updateSizeOverrides(button, [](auto& s) { s.minHEm = 1.5f; s.shrinkPriority = 1; })`，校验通过后一次提交。
- R16 让 `LayoutCandidate` 支持相同的局部编辑及 `setWarnOnCompression`。第一次局部编辑复制该控件当时的尺寸设置，后续编辑以同一候选中的结果为准。整组替换或局部编辑均先校验，失败保留原方案。正式约束变化后，按需重新建立候选快照。
- 上例用波形下限计算紧凑档能否完整保留其他行。选择紧凑档时提交 `compact`，波形能按剩余高度在下限和上限之间伸缩。在[旁白工作台](../examples/responsive_layout/main.cpp)中，完整、紧凑都放不下时另选精简档。

#### 按预览和滚动区净宽安排表单（R13）

普通下拉框 `combo(id)` 的 `index` 默认是 0，搜索下拉框 `searchCombo(id)` 默认是 -1（未选择）。赋予 `current` 或 `selected` 一个有效的 `int*` 后，该外部变量独占选中值。置空指针后恢复各自的局部索引。`selection()` 读取当前生效值。程序赋值和回填均不触发回调。普通下拉框在用户实际改选且写回完成后调用一次 `onChange(int)`，搜索下拉框沿用每次确认选项都通知的约定。

`inputTextMultilineString(id)` 使用 `InputTextMultiline<Id, 0>` 直接编辑 `value` 借用的 `std::string`。设 `lines` 指定期望行数，`onChange` 在编辑后收到字符串。切换文档时更新输入名称以区分编辑会话，释放文档前解除借用。

`Combo` 和 `SearchCombo` 保留原来的伸展 `hint`。在有字体上下文的帧内，`requiredWidth()` 测量当前预览，`requiredWidth(ComboWidth::Longest)` 测量最长选项，`requiredWidth("完整文案")` 直接测量拟选文字，无需先修改选项。结果包含可见标签、间距、箭头和局部样式下的内边距。后端将描边绘在框内。无有效选择时普通下拉框测空预览，搜索下拉框测占位符，后者的空列表也以占位符测最长项。

`ScrollArea` 和 `SubWindow` 的 `onContentWidth` 在进入可见子窗后、测量和绘制本次子项前调用。传入的宽度已扣该子窗左右内边距和本帧实际占宽的纵向滚动条。预排时不调用。以下假设无边距的 `row` 是滚动区直接子项，包含两个等宽下拉框和复选框，完整与缩写选项按相同索引排列。

~~~cpp
scroll.onContentWidth = [&](float width) {
    const float toggle = std::ceil(hintOf(dpo, {}).w);
    setFixedWidth(dpo, toggle);
    const float required = std::max(device.requiredWidth("CPU（基础包训练）"),
                                    precision.requiredWidth("FP16（混合精度）"));
    LayoutCandidate full;
    full.setFixedWidth(device, required);
    full.setFixedWidth(precision, required);
    const bool useShort = full.measureAtWidth(row, width).w > width;
    device.items = useShort ? shortDevices : devices;
    precision.items = useShort ? shortModes : modes;
};
~~~

将回调绑定在控件挂载后，确保所引用对象在回调期间仍然有效。行内分配策略由应用配置。可用 `LayoutRecord::previewFits` 检查实际选用的预览和标签是否有足够宽度保留完整内边距，空值表示未测。应用自行保存 `useShort` 即可区分业务缩写和完整文案。开启 `setRequireFullText` 后，下拉框以当前预览所需的尺寸检查截断。祖先裁剪仍需单独查看。

#### 按窗口检查布局

保存 `auto token = host.onLayoutIssue(callback, true)` 的返回值可同时接收帧记录并显示边框，省略第二个参数只接收记录。`token.reset()` 释放最后一个令牌后取消订阅。UI 线程在每次布局完成后将 `const Mk::wg2::LayoutFrame&` 交给回调，跨回调使用时复制所需字段。

- `records` 使用 ImGui 屏幕坐标，按父索引和控件路径定位，包含有效字号、分配与裁剪范围、可取得的测量、提交和命中矩形。未知值为空。缓存回放用 `replayed` 标识。
- `issues` 用 `node` 和可选的 `sibling` 索引本帧记录，缺省索引为 `noLayoutNode`。`excess.w/h` 表示相应轴的超出量。同层冲突检查针对行、列、网格和换行中已知的交互范围。叠放与锚点允许重叠。
- `setRequireFullText(button)` 启用必读文案检查。有测量值时比较分配宽高和测量宽高，任一轴不足超过 0.01 px 产生 `TextTruncated`。它只控制诊断，不能保证文本实际排下。
- `setWarnOnCompression(button)` 显式开启自然尺寸警告，传 `false` 关闭。分配宽高比测量值少超过 0.5 px 时产生 `CompressedBelowHint`。也能定位直接布局的按钮和分到零尺寸的受检节点。若同一处已报告 `TextTruncated`，只保留该错误。用 `issue.severity() == LayoutSeverity::Warning` 区分警告与错误，允许缩小的波形可保持默认关闭。
- 查看祖先布局缺口时，从目标记录按 `parent` 追溯到 `noLayoutNode`，并核对实际 `hit` 的宽高。未收集到的区域保持未知，空问题列表只表示已启用的检查通过。

R14 的 `record.enabled` 包含父级禁用。用 `record.hitState()` 解读本帧数据，已提交且有正面积命中区为 `Available`，禁用为 `Disabled`，命中面积经裁剪归零为 `Clipped`，无提交数据为 `NoSubmissionData`，回放为 `Replayed`。已提交但没有提供命中信息的文本或自绘项保留 `Unknown`。以下例子只记录结构标识和问题名称，路径各段须使用稳定的控件名。

~~~cpp
for (const auto& issue : frame.issues) {
    const auto& record = frame.records.at(issue.node);
    std::println("{} {}", record.path, layoutIssueName(issue.kind));
}
for (const auto& record : frame.records) {
    if (record.role != LayoutRole::Button) continue;
    switch (record.hitState()) {
    case LayoutHitState::Available:        break;
    case LayoutHitState::Disabled:         std::println("{} disabled", record.path); break;
    case LayoutHitState::Clipped:          std::println("{} clipped", record.path); break;
    case LayoutHitState::NoSubmissionData: std::println("{} no submission data", record.path); break;
    case LayoutHitState::Replayed:         std::println("{} replayed", record.path); break;
    case LayoutHitState::Unknown:          std::println("{} unknown", record.path); break;
    }
}
~~~

#### 自绘子项和裁剪

单个自绘主体可以调用 `reportLayoutItem(body, hit)`，重复调用会覆盖同一条记录。多个子项在绘制时逐一调用 `reportLayoutPart`，会追加带父索引的 `LayoutRole::Part` 记录。使用稳定的局部结构名，避免写入用户正文、文件路径或其他隐私信息。以下矩形使用屏幕坐标，`natural` 为省略前测量的 `Size`。

~~~cpp
reportLayoutPart("title", titleBox, {.measured = natural, .requireFullText = true,
    .requireUnclipped = true, .checkOverlap = true});
reportLayoutPart("badge", badgeBox, {.hit = badgeBox, .checkOverlap = true});
~~~

子项主体和命中区超出父节点的分配范围会报告 `Overflow`。命中区按祖先和当前窗口 Canvas 裁剪后再检查同父级的 `HitConflict`。当两个子项都启用 `checkOverlap` 时，检查可见主体相交并报告 `PartOverlap`。装饰叠层可设 `allowOverlap` 排除相交检查。滚动区边缘通常允许裁剪，仅对需要完整显示的主体设置 `requireUnclipped`，裁剪损失超过 0.5 px 时报告 `Clipped`。在对应的 `pushClip` 和 `popClip` 之间上报。

`reported` 表示该记录由应用主动上报。几何缓存命中时不执行自绘回调，父记录标记 `replayed`，不复制旧帧的子项或命中区。依赖动态文本或交互上报的控件应按需重新绘制。未订阅时上报入口不创建帧记录或路径。综合用法见[响应式布局示例](../examples/responsive_layout/main.cpp)。

#### 子窗贴边与多行文本（R12、R15）

`ChildRegion::body` 的参数仍是窗口局部坐标。在回调开始时用 `metrics::screenContentRect()` 取得贴边矩形，让绘制和上报使用同一个值。R12 将子窗按像素取整后的可绘制范围与原始浮点分配相交，保留滚动偏移。诊断用 `allocated` 记录原分配，`childBounds` 记录子窗贴边范围，子项的 `clip` 反映祖先及画布实际裁剪。额外内边距仍会缩小可用内容。无需为坐标取整手动预留 1 px。

~~~cpp
region.body = [&](const Vec2&) {
    const auto box = metrics::screenContentRect();
    auto canvas = Canvas::window();
    canvas.rectFilled(box, color(ColorSlot::ChildBg));
    reportLayoutPart("edge", box, {.requireUnclipped = true});
    const auto caption = metrics::wrapText(box, content, metrics::fontSize(), 6);
    canvas.textWrapped(caption, color(ColorSlot::Text));
};
~~~

`metrics::wrapText` 以字号的 1.45 倍为行高，按 UTF-8 码点分行，保留显式空行，只放入完整行。正的 `maxLines` 进一步限制行数。`height` 为占用高度，`lines.size()` 为行数，`truncated` 表示有内容未排入。省略号 `...` 放在可见末行内，宽度不足以容纳省略号时只保留能放下的文字。放不下一整行时，非空输入返回零行并标记截断。绘制复用已排好的各行，须保持测量时的字体。原 `Canvas::textWrapped(box, text, color, size, maxLines)` 仍只受宽度和行数限制。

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

1. `Mk::Window<T>` 把参数转交给 `T`。模型、服务和视图成员完成构造，视图此时还不能访问控件。
2. 校验父窗口、位置与尺寸，预留带代次的身份。引擎准备窗口状态和需要的原生宿主，此时外部查询不到业务对象。
3. 在最终地址上执行一次 `layout()`。Builder 把普通控件直接装配到根。每个组件先就位，再执行它的 `layout()`，因此组件内部可安全借用自己的成员。
4. 建立树链接和属性通知。每个组件的局部树就绪后，关联它的 `ui`，执行可选的 `init()`。只有描述写了 `.connect(...)` 才继续调用对应的成员。嵌套时先完成内部组件，再完成外部组件。框架按照页簿目录自动装配导航。
5. 根视图已经关联，窗口 `init()` 可以使用 `window[]` 并安装事件。没有该成员也可正常显示。成功后发布登记，初始隐藏，显式 `show()` 后参与呈现。

**【边界】** 不能在 `layout()` 内通过自身视图访问尚未建好的根。组件回调可以捕获已就位的 `this`。窗口初始化失败时撤销树链接，停止投递，释放已创建的宿主。不会对外发布一半完成的实例。

<a id="layout-changes"></a>

### 9.2 显示、复用与内容变化

一扇逻辑窗口有一个根。工具栏、内容区和状态栏放在这个根里。片段展开为同级子项，组件带有自己的局部根和视图。固定结构通过属性更新内容。数量随业务变化时使用动态列表、网格、页签或页簿，节点身份与业务键分开管理。

| 场景 | 保持的内容 | 使用方式 |
|---|---|---|
| 隐藏再显示 | 业务对象、输入缓冲、按钮事件和资源借用 | `hide()`、`show()` |
| 停靠或浮动 | 逻辑 ID、局部根、视图和发送端 | `dock(...)`、`floatOut(...)` |
| 同类窗口并存 | 类型相同，每次构造生成独立实例 | 在各自作用域保存 `Mk::Window<T>` |
| 观察窗口 | 只记录代次、身份和投递能力 | `app.weak()`，使用时检查是否有效 |
| 观察控件 | 只借用当前节点 | `node.weak()`，解绑后 `get()` 返回空 |

<a id="close"></a>

### 9.3 关闭、退出与默认清理

`close()` 触发关闭决策。默认同意关闭。工具窗可以在 `init()` 中登记 `window.onCloseRequest([] { return Mk::CloseAction::Hide; });`。有未保存内容时可以返回 `Reject`。`Mk::engine().quit()` 先收集顶层窗口的决定。

关闭获准后，框架拒绝新的投递，先处理后代窗口，再处理父窗口。`window.onClosing(fn)` 在本窗解绑前执行，可选地保存布局。解绑时释放输入和订阅、撤销页面映射、使节点与视图失效、清空借用指针，随后释放控件存储。GPU 资源按最后一次在途使用完成的时间回收。

**【约定】** `close()` 结束逻辑窗口，外层对象按 C++ 作用域析构。提前释放包装器时，框架发起收尾。如果身处派发或绘制中，业务对象保留至安全解绑。窗口不可复制或移动。服务、文件等自有资源用成员析构管理，独占资源用 `std::unique_ptr`。跨窗不相互持有拥有型指针，给后台线程值消息发送端即可。

<a id="resources"></a>

### 9.4 类型化资源与 RAII

先写没有任何资源参数的布局。需要数据时，在业务窗口的 `layout()` 返回前使用 `.bind`。这一操作改变最终描述的静态类型，`Mk::View<Training>` 的声明保持不变。

~~~cpp
import std;
import mkui;
using namespace Mk::ui;

namespace TrainingUI {
    auto layout() {
        return column("root"_id).margin(20).spacing(12).children(
            label("status"_id, "等待开始"),
            progressBar("progress"_id),
            button("start"_id, "开始")
        );
    }
}

struct Training {
    static constexpr auto title = "训练";
    std::string status = "等待开始";
    float progress = 0.0f;
    Mk::View<Training> window;

    auto layout() {
        return TrainingUI::layout()
            .bind("status"_id, status)
            .bind("progress"_id, progress);
    }

    void init() {
        window["start"_id].onClick([this] {
            status = "正在训练";
            progress = 0.4f;
            window["status"_id].invalidate();
            window["progress"_id].invalidate();
        });
    }
};

int main() {
    Mk::Window<Training> app;
    app.show();
    return Mk::engine().run();
}
~~~

| 场景 | 静态类型与访问 |
|---|---|
| 纯 UI | 无资源的控件没有资源指针字段，无需传空值。显示 Builder 的初值 |
| 标签、进度条 | 分别借用一个可读字符串、一个数值。测量和绘制直接读取所借用的字段。`resource()` 返回保留只读性的类型化指针 |
| 按钮及其他常规叶控件 | 允许 `.bind("start"_id, model, service)`。回调用 `resource<Model>()` 访问唯一类型，重复类型用 `resource<0>()`、`resource<1>()` 按位置访问。文本框等控件借用外部对象后仍按自身的输入规则工作，业务通过资源指针显式读取数据 |
| 更新 | 外部普通字段变更后显式 `invalidate()`。更换同类型左值用 `rebind(other)`。受控属性赋值自行通知 |
| 查找 | 绑定目标须在当前布局中唯一。组件内部的资源由该组件自己的布局绑定，组件之间通过 `connect` 注入依赖 |

借用对象必须活到最后一次使用。临时对象和裸指针不能作为绑定实参。组件借用自己的成员时，布局必须在最终组件实例上构造。不要借用 `layout()` 的局部变量。直接绑定字段省去逐帧扫描、字符串查找和类型擦除派发。`.connect` 只在装配时运行一次，由业务决定如何响应事件。一个显示字段只选一个数据来源。

<a id="messages"></a>

## 10. 窗口通信与跨线程投递

### 10.1 依赖方向

第 3 节工作台使用 `Open`、`SetStatus` 和 `AppendLog` 等值消息。入口创建窗口后接线。接收者在自己的 UI 线程中修改控件。下面是可独立编译的双窗口示例。

~~~cpp
import std;
import mkui;
using namespace Mk::ui;

struct Open {};
struct SetStatus { std::string text; };

struct App {
    static constexpr auto title = "工作台";
    Mk::Sender<Open> openTraining;
    Mk::View<App> window;

    auto layout() {
        return column("root"_id).children(
            label("status"_id, "等待打开"), button("open"_id, "打开训练"));
    }

    void init() {
        window["open"_id].onClick([this] {
            if (!openTraining.post(Open{})) window["status"_id].text = "训练窗口不可用";
        });
    }

    void onMessage(SetStatus message) {
        window["status"_id].text = std::move(message.text);
    }
};

struct Training {
    static constexpr auto title = "训练";
    Mk::Sender<SetStatus> status;
    Mk::View<Training> window;

    auto layout() { return label("notice"_id, "已打开训练窗口"); }

    void init() {
        window.onCloseRequest([] { return Mk::CloseAction::Hide; });
    }

    void onMessage(Open) {
        window.show();
        (void)status.post(SetStatus{"训练窗口已打开"});
    }
};

int main() {
    Mk::Window<App> app;
    Mk::Window<Training> training(app, Mk::Floating{}.size(480, 320).center());
    app->openTraining = training.endpoint<Open>();
    training->status = app.endpoint<SetStatus>();
    app.show();
    return Mk::engine().run();
}
~~~

双方的 `Sender` 都不拥有对方。父子层级负责布局与关闭顺序，独立的第三个窗口也可用同一方式接线。只在 UI 线程内需要即时访问业务对象时，使用 `Mk::engine().find<T>(id)` 并检查返回值。

### 10.2 发送端和队列

消息按值或拥有明确寿命的只读快照交付。引擎在 UI 线程按实例 ID、代次和关闭状态再次确认接收者。禁止捕获跨线程控件引用、窗口裸指针或将失效对象放进待执行闭包。

**【设计】** `app.endpoint<M>()` 在编译期检查 `T::onMessage(M)`。发送端只公开消息类型。内部保存目标 `WindowId`、队列弱引用和由接收类型生成的无捕获派发函数。A 持有 B 的弱句柄，B 持有发往 A 的发送端，双方都不延长对方生命周期。控制器避免在响应消息时无条件回发同一命令。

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
| 命名 | 业务类型用 `Training`，拥有者别名用 `TrainingWindow`。窗口成员用 `Mk::View<Training> window;`，组件用 `Mk::View<TaskPanel> ui;` |
| 区域模块 | 纯布局函数返回 Builder。只拼接相邻子项用 `fragment`。需要复用交互时，组件保存局部视图并提供 `connect`，见[分模块约定](#modular-ui) |
| 布局与模型 | 布局描述初值与结构。业务模型只持有数据和操作，显示格式与控件路径集中在组件或窗口 |
| 实例 | 每个 `Mk::Window<T>` 触发一次装配。作用域保持窗口存活。窗口、组件与可变控件都按实例独立 |
| 借用 | 被借用的业务成员要活到解绑结束。按钮事件在 `init` 或 `connect` 中安装，跨线程只传值消息 |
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
| `docs/` | 使用说明、设计、验收范围和教程 |

源码工程和独立 SDK 示例共用 [examples/targets.cmake](../examples/targets.cmake)。前者通过 `Mk::mkui` 别名链接当前源码，后者通过同名导入目标链接正式安装包。七个示例和十五个教程的构建方式见[构建预设](../README.md#构建)、[安装与消费](../README.md#安装与消费)和[教程](../tutorials/README.md#构建与运行)。`default` 与 `cli` 分别使用 Visual Studio 和命令行构建树。智能提示按配置、目标分别整理模块文件，不向安装包导出本地目录。

<a id="acceptance"></a>

## 15. 验收与性能度量

**【约定】** 下表规定界面、窗口、输入、消息、渲染和 SDK 应满足的行为。每次验收记录运行环境、筛选条件、操作和观测结果。离线用例、真实窗口、硬件交互与性能采样分别记录。已完成的范围见[验收说明](mkui-acceptance.md)。

### 15.1 功能矩阵

| 编号 | 操作 | 通过条件 |
|---|---|---|
| UI-01 | 同一类型开两个计数器，交替点击、重置、关闭其中一个 | 每个逻辑窗口各自构造一棵树并绑定一次，数值独立。关闭时先释放本窗控件树，再析构业务实例 |
| UI-02 | 用 `window["buttons"_id]["add"_id]` 逐层访问，另测缺失、重复、跨分支同名 ID 和给标签绑定按钮动作 | 有效路径保留真实引用类型，缺失、歧义和错误控件接口均有编译期诊断，分支间不串用 |
| UI-03 | 把工具栏拆成片段并展开到同一行 | 最终同级 ID 在编译期检查，片段无额外布局和边距 |
| UI-04 | 构造纯 UI 任务工作台 | 三个面板有独立的标题和局部根，不要求业务对象 |
| UI-05 | 分别在构造控件、业务绑定及提交挂载时注入失败 | 无半成品可查，不触发业务回调或访问已析构的资源。已构造对象各析构一次，其他窗口继续运行 |
| UI-06 | Gallery 遍历 30 页，切换主题、检查器显隐与分组，重复打开同一页 | 页数、顺序、标题、有效边界和导航一致，状态保留，回调及订阅不重复 |
| UI-07 | 两个控件借用同一资源，换绑后隐藏、恢复、关闭 | 旧资源不再被访问。关闭后借用清空，资源由所有者释放一次 |
| UI-08 | 页面嵌入卡片和复合组件，自定义访问函数公开多个子项 | 每个子节点访问一次，装配在内容就位后完成，清理按子先父后执行 |
| UI-09 | 用[多文件计数器](#modular-counter)依次增加两次、减少一次、重置，隐藏再显示后增加一次 | 窗口只登记 `root`，两个区域各绑定一次。含初值的显示顺序为 `0 → 1 → 2 → 1 → 0 → 1`，显隐不触发重新绑定 |
| UI-10 | 运行连接版工作台，依次点击三个开始，再暂停推理、重置下载 | 训练、推理、下载进度分别到 40%、20%、80%，暂停和重置只改变对应实例 |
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

相关用例可从 [Builder](../test/wg2_builder_test.cpp)、[控件树](../test/wg2_core_test.cpp)、[布局](../test/wg2_window_layout_test.cpp)、[调度与消息](../test/wg2_window_post_test.cpp)、[真实窗口](../test/wg2_window_post_native_test.cpp) 和 [导航](../test/wg2_nav_test.cpp) 的既有场景继续扩展。[两版工作台验证程序](../test/workbench_smoke.cpp)直接导入各自的工作台模块。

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
| 声明布局与访问控件 | 静态路径类型、重复 ID、单次构造、关闭后视图和弱引用失效 | `Wg2Builder`、`Wg2PostNative.Typed*`、分模块计数器 |
| 页面和事件 | 默认装配、页面自删、嵌套订阅、解绑后回调失效 | `Wg2Nav`、`Wg2Comm`、Gallery |
| 窗口与工作区 | 父子释放、隐藏与关闭、停靠位置、浮动恢复和模态输入 | `Wg2Layout.Window*`、`Wg2P3`、工作台 |
| 异步调度和渲染 | 批次顺序、队列容量、过期快照、纹理版本和交换链回收 | `Wg2Post`、`Wg2PostCapacity`、`Wg2Acceptance` |
| SDK 与文档 | 安装清单、模块与库配置一致、独立消费、链接和示例路径 | `examples/`、`tutorials/`、`cmake/mkuiConfig.cmake.in` |

性能比较须固定窗口数、可见控件数、版本、设备和采样方法。
