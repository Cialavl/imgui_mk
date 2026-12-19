# MKUI

## 项目介绍

MKUI 是基于 Dear ImGui 的 C++23 桌面界面库，适合开发数据面板、调试工具和多窗口工作台。

通过 `import mkui;` 导入公开接口后，用一个 C++ 结构体就能定义一扇窗口。在 `layout()` 中排列控件，在 `init()` 中绑定事件，通过 `Mk::View` 读写控件属性。

- **布局与控件**　用行、列和网格组合表单、树、表格和虚拟列表。编译器会检查静态控件路径。
- **窗口与工作区**　面板可以在停靠区和独立窗口之间切换。应用可以保存布局，下次启动时恢复。
- **输入与渲染**　SDL3 在 UI 线程处理窗口和输入，Vulkan 在独立线程渲染。界面默认按需重绘，后台任务可以向窗口投递消息。

[控件画廊](apps/gallery/README.md) · [系列教程](tutorials/README.md) · [框架设计](docs/mkui-design.md) · [验收范围](docs/mkui-acceptance.md) · [测试说明](test/README.md)

## 安装部署

### 准备环境

以下步骤使用 Windows x64 和 Release 静态运行库（`/MT`）。请在 **x64 MSVC 开发者 PowerShell** 中打开仓库根目录。

| 依赖 | 要求 |
| --- | --- |
| 编译工具链 | MSVC 19.52 或更高版本，支持 C++23 模块和 `import std;` |
| 构建工具 | CMake 4.5 或更高版本、Ninja |
| SDL3 | 3.4.22 静态包，提供 `SDL3::SDL3-static`，运行库与 MKUI 一致 |
| Vulkan SDK | 包含 `glslc`，用于编译着色器 |
| 显卡与驱动 | 支持 Vulkan 图形和呈现、`VK_KHR_swapchain` 及 `VK_EXT_swapchain_maintenance1` 的呈现栅栏功能 |

仓库已包含 Dear ImGui 源码。只有启用 `BUILD_TESTING` 时才需要额外提供使用相同运行库的 GoogleTest。

### 构建

将下面两个路径改为本机安装位置。`$sdl` 指向包含 `SDL3Config.cmake` 的目录，`$vulkan` 指向 Vulkan SDK 根目录。

```powershell
$sdl = "C:/Cpp_Libs/mt/lib/Release/SDL3/cmake"
$vulkan = "C:/VulkanSDK/1.4.363.1"

cmake --preset cli -DBUILD_TESTING=OFF "-DSDL3_DIR=$sdl" "-DVulkan_ROOT=$vulkan"
cmake --build --preset cli --target imgui_mk
```

想先看看控件效果，可以直接构建并启动 Gallery。左侧选择示例，右侧查看交互效果和对应代码。

```powershell
cmake --build --preset cli --target gallery
.\build\release\apps\gallery\gallery.exe
```

[命令行预设](CMakePresets.json) `cli` 使用 `build/release`。在 Visual Studio 中打开仓库根目录时，选择 `default` 预设，构建目录为 `out/build/release`。两个预设共用[依赖路径设置](cmake/MkuiPresets.json)，默认开启测试目标，可通过 `GTest_DIR` 指定 GoogleTest 的包目录。

### 安装与消费

要在自己的 CMake 工程中使用 MKUI，继续在同一个 PowerShell 窗口中安装 SDK。

```powershell
$sdk = "$PWD/build/sdk"
cmake --install build/release --prefix "$sdk"
```

安装目录中，`lib` 存放静态库和模块编译产物，`share/mkui/modules` 存放公开模块源码，`lib/cmake/mkui` 提供 CMake 包，`docs` 包含文档和教程。应用须使用与 SDK 一致的模块工具链和运行库。

Gallery 是可选组件。若已构建，可用下面的命令将它安装到 `bin/gallery.exe`。

```powershell
cmake --install build/release --prefix "$sdk" --component Gallery
```

部署应用时，目标机器需要满足上面的显卡与驱动要求。着色器已在构建时编入库中。显示中文时，MKUI 默认依次查找系统中的微软雅黑、黑体和宋体。

## 使用教程

### 创建一个计数器

在与仓库同级的位置新建 `mkui-counter` 目录，放入下面两个文件。程序启动后显示数字 `0`，每次点击“增加”时数字加一，点击“重置”时回到 `0`。

**`CMakeLists.txt`** 通过 `find_package` 找到已安装的 SDK，链接 `Mk::mkui` 目标。

```cmake
cmake_minimum_required(VERSION 4.5)
project(counter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

find_package(mkui CONFIG REQUIRED)
add_executable(counter main.cpp)
target_link_libraries(counter PRIVATE Mk::mkui)
```

**`main.cpp`** 定义窗口布局、计数状态和按钮事件。

```cpp
import std;
import mkui;

using namespace Mk::ui;

struct Counter {
    static constexpr auto title = "计数器";
    unsigned count{};
    Mk::View<Counter> window;

    auto layout() {
        return column("root"_id).margin(20).spacing(12).children(
            label("value"_id, "0"),
            row("buttons"_id).spacing(8).children(
                button("add"_id, "增加"),
                button("reset"_id, "重置")
            )
        );
    }

    void init() {
        auto& buttons = window["buttons"_id];
        buttons["add"_id].onClick([this] { setCount(count + 1); });
        buttons["reset"_id].onClick([this] { setCount(0); });
    }

    void setCount(unsigned value) {
        count = value;
        window["value"_id].text = std::to_string(count);
    }
};

int main() {
    Mk::Window<Counter> counter(Mk::Floating{}.size(480, 300));
    counter.show();
    return Mk::engine().run();
}
```

### 构建并运行计数器

仍从 MKUI 仓库根目录执行，沿用安装步骤中的 `$sdk`、`$sdl` 和 `$vulkan`。

```powershell
Push-Location ../mkui-counter
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-Dmkui_DIR=$sdk/lib/cmake/mkui" "-DSDL3_DIR=$sdl" "-DVulkan_ROOT=$vulkan"
cmake --build build/release --target counter
.\build\release\counter.exe
Pop-Location
```

`Mk::Window<Counter>` 构造时先调用 `layout()` 创建控件树，再关联 `window` 视图并调用 `init()`。`show()` 显示窗口，`run()` 启动事件循环。

标签是根布局的直接子项，可以用 `window["value"_id]` 访问。“增加”按钮嵌在一行里，对应路径是 `window["buttons"_id]["add"_id]`。点击按钮后，`setCount()` 更新计数并给标签的 `text` 赋值，框架会自动刷新界面。

### 继续学习

| 想实现的功能 | 参考示例 |
| --- | --- |
| 将计数器拆成模型、界面和事件处理 | [单文件计数器](examples/chain_counter/main.cpp) · [分模块计数器](examples/modular_counter/counter_panel.cppm) |
| 让布局随窗口宽度调整 | [响应式布局](examples/responsive_layout/main.cpp) · [窗口布局](examples/window_layout/main.cpp) |
| 给同一个面板接入不同任务 | [纯界面工作台](examples/workbench/pure/workbench.cppm) · [接入业务的工作台](examples/workbench/connected/workbench.cppm) |
| 浮动和停靠面板、保存工作区、显示后台进度 | [多窗口工作台](examples/workspace/main.cpp) |

在仓库根目录执行 `cmake --build --preset cli --target mkui_chain_counter` 即可用当前源码构建单文件计数器。若要用刚安装的 SDK 构建同一示例，请为独立的 [examples 工程](examples/CMakeLists.txt) 指定安装路径。

```powershell
Push-Location examples
cmake --preset cli "-Dmkui_DIR=$sdk/lib/cmake/mkui" "-DSDL3_DIR=$sdl" "-DVulkan_ROOT=$vulkan"
cmake --build --preset cli --target chain_counter
Pop-Location
```

## 开源许可

下表列出 MKUI 使用的第三方组件和工具。仓库根目录目前没有声明 MKUI 自身的开源许可。

| 组件 | 用途 | 许可 |
| --- | --- | --- |
| Dear ImGui 1.93.1 | 界面绘制及 SDL3 后端，源码随仓库提供 | [MIT](imgui/LICENSE.txt) |
| stb | Dear ImGui 内置的[矩形排布](imgui/include/imstb_rectpack.h)、[文本编辑](imgui/include/imstb_textedit.h)和[字体解析](imgui/include/imstb_truetype.h) | MIT 或公有领域（Unlicense） |
| ProggyClean、ProggyForever | Dear ImGui 内置字体 | [MIT](imgui/src/imgui_draw.cpp#L7899) |
| 日文汉字表 | Dear ImGui 的日文字形范围数据 | [CC BY 4.0](imgui/src/imgui_draw.cpp#L6552) |
| SDL3 | 原生窗口和输入 | [zlib](https://www.libsdl.org/license.php) |
| Vulkan-Headers | Vulkan 接口声明 | [Apache-2.0 或 MIT，按文件标注](https://github.com/KhronosGroup/Vulkan-Headers/blob/main/LICENSE.md) |
| Vulkan-Loader | 加载 Vulkan 驱动 | [以 Apache-2.0 为主，个别文件另有声明](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/LICENSE.txt) |
| Shaderc（`glslc`） | 构建时编译着色器 | [Apache-2.0](https://github.com/google/shaderc/blob/main/LICENSE) |
| GoogleTest | 可选的单元测试依赖 | [BSD-3-Clause](https://github.com/google/googletest/blob/main/LICENSE) |
| CMake、Ninja | 配置和构建工程 | [CMake · BSD-3-Clause](https://cmake.org/licensing/) · [Ninja · Apache-2.0](https://github.com/ninja-build/ninja/blob/master/COPYING) |

SDK 将 Dear ImGui 的许可证安装到 `share/mkui/licenses/imgui/LICENSE.txt`。其他依赖的完整许可条款请查阅对应版本的发行包。
