# imgui_mk 的 C++23 命名模块重构方案

目标是让应用写 `import std;` 和 `import mkui;`，链接 `Mk::mkui` 即可创建窗口、组合静态控件树和编写自定义控件。框架保留 `Mk`、`Mk::wg2` 命名空间。标准库通过 `import std;` 引入。ImGui 的声明、宏和数据布局归后端所有。本文是设计交付，模块名、目录和新增接口均为拟议设计。

## 1. 迁移边界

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

## 2. 模块如何拆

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

## 3. 模板与 ImGui 的分界，以 Button 为例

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

## 4. 优先消除会泄漏到接口的类型

| 现有写法 | 迁移方式 | 需要保留的行为 |
|---|---|---|
| `using Vec2 = ImVec2`、`optional<ImVec4>` | 定义框架 `Vec2`、`Vec4` 及颜色类型，转换只在实现中发生 | 成员访问、列表初始化、颜色通道和现有配色 |
| `ImGuiKey`、原生 Flags、整数颜色槽 | 使用框架枚举，在后端显式映射。补齐原快捷键入口支持的键位 | 快捷键与修饰键组合、控件默认值 |
| `ImFont*`、`ImFont**`、`ImTextureID` | 引入 `FontHandle`、`TextureHandle`，按窗口登记和解析 | 字体重装后解析新字体，窗口关闭时使句柄失效。应用提供的纹理保持原所有权 |
| `Canvas(ImDrawList*)`、`CachedGeometry` 中的原生顶点和索引 | `Canvas::window()` 返回框架画布，缓存数据随 `ChromeCold` 延迟分配，原生绘制列表只在当前帧使用 | 保留局部坐标和屏幕坐标、ID 栈、命中检测、复制语义与图集失效条件 |
| `ImGuiInputTextCallbackData*`、原生表格排序和多选状态 | 公开本次回调有效的编辑事件、排序描述、选择接口 | 输入光标、选区、编辑反馈，以及排序后选择仍指向原数据项 |
| `applyTheme(ImGuiContext*, ...)` 和窗口原生状态 | 以窗口或当前绘制作用域应用主题，原生上下文由窗口实现持有 | 各窗口独立换肤，关闭一窗后另一窗仍可接收输入 |

`window::Impl` 与 `mkui<WindowT>` 需要同批迁移。当前模板用 `requires` 探测 `m_Handle`、`m_ImGuiContext`、`m_TargetFontSize`。过早隐藏字段会使某些分支静默消失。先为默认窗口定义“激活存活上下文、查询目标字号、查询重绘需求”等窄操作，再隐藏原生状态。保留共享窗口句柄、每种窗口类型独立的引擎、在渲染回调中新建窗口时的待合并队列。保留 `setCentralWidget<W>` 的幂等挂载，模板只生成调用 `wg2::layout(root, rect)` 的回调。

## 5. 第三方、测试、工具和程序入口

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

## 6. CMake 与安装包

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

## 7. 实施批次与完成条件

| 批次 | 交付内容 | 完成条件 |
|---|---|---|
| 1. 构建入口与基础接口 | 统一库及教程的 CMake 基线，建立 `mkui` 主接口、基础值类型、模块文件集 | 生产方和消费方都以 C++23 模块为入口 |
| 2. 第一条完整控件路径 | 迁移 `ChromeSlot`、公共控件协议、`Button`、`Label`、度量及缓存调用 | 从应用的自定义 ID 和闭包到库内绘制有完整路径，公开接口不依赖 ImGui |
| 3. 窗口与资源 | 同批迁移窗口、引擎、主题、字体、纹理和事件 | 多窗口生命周期和资源所有权均通过框架类型表达 |
| 4. 控件全集与后端 | 迁移布局、动态容器、输入、表格、多选、自绘、拖放，以及随库编译的第三方实现 | 项目各模块的依赖方向明确，SDK 接口及签名不出现原生 ImGui 类型 |
| 5. 所有消费端 | gallery、教程、测试夹具、用例、基准与示例片段切换到模块 | 实际使用与文档示例一致，工具和测试也显式使用 `import std;` |
| 6. 发布切换 | 收紧第三方依赖传播，安装模块源码和导出元数据，更新消费说明 | 对外只需 `find_package(mkui)`、`Mk::mkui`、`import mkui;` 和 `import std;` |

第一批选 `Button` 的原因是它同时覆盖了用户定义的编译期 ID、具体 lambda、运行时回调、控件状态、文本度量和后端绘制。把这条路径做通后，再迁移窗口和复杂控件，可以尽早确定跨模块调用和 SDK 包装方式。发布时应列出由旧头文件、ImGui 类型和直接访问 `Impl` 迁移到新接口的对应关系，并要求已有 C++ 二进制消费方重新编译。


## 8. 实施状态（2026-12-11）

本文的六个批次已按顺序落地：模块基线、Button/Label 完整路径、窗口与资源、控件全集、消费端（gallery/教程/测试/基准）、
发布切换（安装导出 + 外部工程验证）均已完成，`import std;` 与 `import mkui;` 已是唯一入口形式。
与方案的两处有意偏差（ImGui/GLAD 仍是实现单元私有头而非私有命名模块；叶控件绘制经框架化后端入口保留在接口内联模板）
及验证证据见 [module-migration-report.md](module-migration-report.md)。
