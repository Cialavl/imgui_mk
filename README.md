# imgui_mk

C++23 GUI 库：把 Dear ImGui + GLFW + OpenGL 封进 **C++23 命名模块**。应用只写

```cpp
import std;
import mkui;
```

并链接 `Mk::mkui` 即可创建窗口、组合静态控件树和编写自定义控件。框架保留
`Mk`、`Mk::wg2` 命名空间；**公开接口不出现任何原生 ImGui 类型**——ImGui 的声明、
宏和数据布局归后端（`imgui_mk/src/` 的实现单元）所有。设计与迁移依据见
[docs/imgui-header-refactor.md](docs/imgui-header-refactor.md) 和
[docs/module-migration-cookbook.md](docs/module-migration-cookbook.md)。

## 模块结构

| 模块 / 分区 | 内容 | 源文件 |
|---|---|---|
| `mkui` | 主接口（重导出全部分区） | `imgui_mk/modules/mkui.cppm` |
| `mkui:types` | 值类型：`Vec2/Vec4/Color32`、`FixedString/Id`、`Size/Rect/Policy`、`Key/ColorSlot/…` 标志位、`Chrome` 状态槽 | `modules/types.cppm` |
| `mkui:backend` | 唯一接触原生渲染后端的接口层（框架类型入/出；实现全部在 `src/backend_*.cpp`） | `modules/backend.cppm` |
| `mkui:style` | `Theme`、字体/纹理句柄、颜色工具 | `modules/style.cppm` |
| `mkui:widget` | 控件协议 `StaticWidget`、`drawWidget/layout`、`Canvas`、度量/命中测试、几何缓存 | `modules/widget.cppm` |
| `mkui:layout` | `VBox/HBox/Grid/Wrap/Overlay`、`AnyWidget/RuntimeList/RuntimeTabs/RuntimeGrid`、原生作用域容器 | `modules/layout.cppm` |
| `mkui:controls` | 控件全集（原子/输入/显示/容器/复合/停靠，分为 6 个物理分区） | `modules/controls_*.cppm` |
| `mkui:events` | `EventBus` / `ThemeChanged` | `modules/events.cppm` |
| `mkui:window` | `Mk::window`（pimpl）、`Mk::mkui<WindowT>` 引擎、`MainWindow`、`UiContext` | `modules/window.cppm` |
| `mkui:window_layout` | 窗口级内容布局引擎（直接子项登记/分行列/叠放/锚点/裁剪/绘制） | `modules/window_layout.cppm` |
| `mkui:util` | `mk::string<N>`、i18n、动效、平台集成（资源管理器/剪贴板） | `modules/util.cppm` |

公开模块只导入标准库和其它公开分区：消费方构建 BMI 时**不需要** ImGui/GLFW/GLAD 头文件。
仓库随附的 `imgui/`、`glad/` 仅由 `imgui_mk/src/` 的模块实现单元编译，不随 SDK 安装。

## 构建

依赖：**CMake 4.5+、Ninja 生成器、MSVC 19.52+（VS 2022/2026 工具集）**。
`import std` 只支持 Ninja 生成器（Visual Studio 生成器不支持 `IMPORTED` 目标的 BMI），
因此本工程强制 Ninja；开发者仍可在 Visual Studio 中打开 CMake 工程并选用 Ninja 预设。

默认 **/MT 静态运行库**（Debug 为 /MTd）。GLFW 优先用**源码**（默认 `C:\Cpp_Libs\src\glfw-3.5.1`），
源码目录不存在时自动回退到**已安装的 glfw3 包**（默认探测 `C:/Cpp_Libs/mt/lib/Release/glfw`、
`C:/Program Files/glfw3`）：

```bash
# 需要 MSVC 环境：VsDevCmd.bat -arch=amd64 包装
cmake -S . -B out/build/x64-Release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/x64-Release --target imgui_mk gallery unit_tests mkui_hello_modules --parallel 12
ctest --test-dir out/build/x64-Release/test --output-on-failure
```

构建选项：
- `-DMKUI_STATIC_RUNTIME=OFF`：改用动态 CRT（/MD、/MDd；消费方也必须一致）
- `-DMKUI_GLFW_SOURCE_DIR=...`：指定 GLFW 源码目录（存在即源码构建）
- `-DMKUI_GLFW_FROM_SOURCE=OFF`：强制使用已安装的 glfw3
- `-DMKUI_GLFW_PREFIX=...`：已安装 glfw3 的候选前缀，分号分隔
- `-DMKUI_ASSIMP_PREFIX=...`：已安装 Assimp 的候选前缀，分号分隔（可选依赖）

## 使用

```cpp
import std;
import mkui;

int main() {
    Mk::wg2::setDefaultTheme(Mk::wg2::scaledForMonitor(Mk::wg2::Theme::dark()));

    using namespace Mk::wg2;
    using Root = VBox<Id("root"),
        Label<Id("title")>,
        HBox<Id("bar"), Button<Id("ok")>, Button<Id("cancel")>>>;
    Root root;
    root.at<Id("title")>().text = "Hello mkui";

    Mk::MainWindow<Mk::window> window("mkui demo");
    window.setContent(root);   // 一行挂载：父节点/树初始化/中央布局都由框架完成
    window.run();
}
```

### 窗口级布局

窗口可以直接管理多个同级控件（工具栏 / 编辑区 / 状态栏…）：`setLayout` 选策略，`setPadding` 设四边
内边距，`addWidget` 按顺序登记，`setCentralWidget` 标记可原位替换的中央项。完整契约与验收项见
[docs/wg2/window-layout-requirements.md](docs/wg2/window-layout-requirements.md)，可运行示例见
[`examples/window_layout/main.cpp`](examples/window_layout/main.cpp)（构建目标 `mkui_window_layout_demo`）。

```cpp
window.setLayout(Mk::wg2::ColumnLayout{.spacing = 8.0f});
window.setPadding(Mk::wg2::Insets{16.0f, 12.0f, 16.0f, 12.0f});
window.addWidget(toolbar);                 // 固定高 48
window.setCentralWidget(editor);           // 权重 1，后续可原位替换
window.addWidget(status);                  // 固定高 24
```

标签/按钮/输入框/复合控件都可直接 `addWidget`；自由定位用 `AnchorLayout` +
`Placement::anchors(...)`，叠放用 `OverlayLayout` + `Placement::withPointerPassthrough()`。

## 安装与消费

```bash
cmake --install out/build/x64-Release --prefix C:/Cpp_Libs/mt/lib/Release/mkui
```

安装布局（模块化 SDK）：

```
share/mkui/modules/*.cppm        公开模块接口源码（消费方用自己的工具链生成 BMI）
lib/mkui.lib imgui.lib glad.lib  静态库
lib/cmake/mkui/                  mkuiConfig.cmake + mkuiTargets.cmake + C++ 模块元数据
docs/                            README + 教程 + 测试/控件说明
```

消费方工程（**必须** CMake 4.5+、Ninja、与产出方相同的 MSVC 工具集与 /MT 运行库）：

```cmake
cmake_minimum_required(VERSION 4.5)
project(app LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
find_package(mkui REQUIRED)               # 目标 Mk::mkui（glfw3 由 find_dependency 解析）
add_executable(app main.cpp)
set_target_properties(app PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_link_libraries(app PRIVATE Mk::mkui)
```

```cpp
import std;
import mkui;
int main() { /* ... */ }
```

> `mkuiConfig.cmake` 会把消费方 CRT 统一设为静态 `MultiThreaded`（/MT、/MTd）；
> 若消费方显式指定了其它 CRT，链接期会报 RuntimeLibrary 不匹配。

## 测试

`unit_tests` 是 `mkui_tests` 模块的可执行入口：每个 `test/*_test.cpp` 是模块实现单元
（`module mkui_tests;` + `import mkui; import mkui_test_support;` + gtest 静态注册）。
`mkui_test_support` 模块提供离线 ImGui 上下文、帧驱动与鼠标/键盘注入夹具。

```bash
ctest --test-dir out/build/x64-Release/test --output-on-failure
unit_tests --gtest_filter=Wg2Layout.*        # 按层过滤
wg2_bench                                    # 文本度量/截断微基准（不进 ctest）
```

## 教程

`tutorials/` 是独立 CMake 工程：每课一个独立模块（`mkui_tutorial.lesson00`…`lesson13`、`lesson99`）+
普通 `main` 启动翻译单元，经 `find_package(mkui)` 使用已安装的包：

```bash
cd tutorials
cmake --preset default
cmake --build build/release --parallel 12
```

（默认从 `C:/Cpp_Libs/mt/lib/Release/mkui` 找包；换目录用 `-DMKUI_ROOT=...`。）

## 目录

| 目录 | 说明 |
|---|---|
| `imgui_mk/modules/` | 公开模块接口单元（SDK 发布内容） |
| `imgui_mk/src/` | 模块实现单元（唯一接触 ImGui/GLFW/GLAD/Windows SDK 的地方） |
| `apps/gallery/` | 控件画廊（模块 `mkui_gallery`） |
| `test/` | gtest 用例模块 + 夹具模块 + 微基准 |
| `tutorials/` | 教学课程（lesson00–13 + 诊断 lesson99，共 15 个可执行目标；2 篇附录） |
| `examples/hello_modules/` | 最小消费方示例（`import std; import mkui;`） |
| `imgui/`、`glad/` | 仓库随附的第三方源码（只供实现单元编译，不发布头文件） |
| `docs/` | 方案、迁移手册、测试/控件说明 |