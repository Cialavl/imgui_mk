# MKUI

MKUI 是基于 Dear ImGui 的 C++23 界面库。业务程序使用 `import mkui;`。SDL3 在 UI 线程处理窗口和输入，Vulkan 在渲染线程消费帧快照。内嵌窗共享宿主，浮动窗拥有独立原生窗口。

[设计与接口](docs/mkui-design.md) · [验收范围](docs/mkui-acceptance.md) · [计数器](examples/chain_counter/main.cpp) · [分模块计数器](examples/modular_counter/counter_window.cppm) · [工作台](examples/workspace/main.cpp) · [窗口布局](examples/window_layout/main.cpp) · [Gallery](apps/gallery/README.md) · [教程](tutorials/README.md) · [测试](test/README.md)

独立编辑器基础库 MkEditor（设计提案） · [架构设计](docs/mkeditor-design.md) · [分阶段实现计划](docs/mkeditor-roadmap.md)

## 使用

~~~cpp
import std;
import mkui;
using namespace Mk::ui;

struct Counter {
    static constexpr auto title = "计数器";
    int count{};
    Mk::View<Counter> window;

    auto layout() {
        return column("root"_id).margin(20).spacing(12).children(
            label("value"_id, "0"), button("add"_id, "增加"));
    }

    void init() {
        window["add"_id].onClick([this] {
            window["value"_id].text = std::to_string(++count);
        });
    }
};

int main() {
    Mk::Window<Counter> counter(Mk::Floating{}.size(480, 300));
    counter.show();
    return Mk::engine().run();
}
~~~

一个业务结构体提供标题和无参 `layout()`。`Mk::Window<T>` 构造时自动登记，装配唯一根并关联成员视图，然后执行可选的 `init()`。只展示界面时可省略视图和初始化。控件路径由编译器检查。

[分模块计数器](examples/modular_counter/counter_panel.cppm)展示局部视图。[纯 UI 工作台](examples/workbench/pure/workbench.cppm)把同一组件摆放三次。[业务工作台](examples/workbench/connected/workbench.cppm)通过 `.connect(job)` 分别连接训练、推理、下载。两个版本共用[面板布局](examples/workbench/ui/task_layout.cppm)。

## 多窗口和链式布局

- 用 `Mk::Window<Panel> panel(parent, Mk::Embedded::right(320))` 创建侧栏，或用 `Mk::Floating().size(480, 320).center()` 创建浮动子窗口。显式调用 `show()`。`floatOut()` 和 `dock()` 在帧边界切换宿主，窗口句柄保持有效。
- 弹出内嵌面板时，原面板在新宿主准备期间继续更新。可通过 `panel.host().embedded()` 判断是否已完成切换。新宿主准备失败会保留原布局。切换完成时间取决于驱动，避免用固定帧数判断。
- 在本窗口的帧回调里调用 `restoreLayout()` 时，新位置和尺寸在下次绘制前生效，多次请求取最后一次。
- `onCloseRequest` 可返回 `Close`、`Hide` 或 `Reject`。`onClosing` 在控件解绑前执行。`engine().quit()` 先收集所有顶层窗口的决定。
- 仅在 UI 线程借用 `app.business()` 和 `app.host()`。工作线程使用提前取得的 `app.endpoint<Message>()` 投递消息。队列满或关闭时应检查投递结果。高频进度的合并方式见工作台。
- 应用可为整个窗口树逐一设置 `setLayoutKey`，然后在根窗口调用 `saveWorkspace()` 获得文本。重建相同业务键和父子关系后调用 `restoreWorkspace(text)`。校验失败返回 `false` 并输出原因。主循环内的成功返回表示已接收恢复请求，实际切换在帧边界完成。应用自行决定保存位置和时机。
- `RuntimeList`、`RuntimeGrid` 和 `RuntimeTabs` 中的 `NodeId` 只在所属容器内有效。 已挂载的 `AnyWidget` 不能移出或被另一控件覆盖，违规操作抛出 `std::logic_error`。大列表可给 `VirtualList::heights` 提供等长的 `RowHeights`，通过 `set` 更新单行高度。
- `VirtualList`、`DataTable`、`FnTable`、`Table` 可设置 `rowKeys`。按源数据顺序提供与 `rowCount` 等长、互不重复的非负整数，留空时沿用源行号。例如 `list.rowKeys = {101, 205, 308};`，筛选后把 `rowCount` 设为 2，并同步改为 `{205, 308}`。
- `VirtualList` 和 `DataTable` 用行键保存选择及滚动锚点。`selected`、`SelectionModel` 和 `MultiSelectModel` 读写业务键，Shift 范围按当前显示顺序计算。`text`、`cell`、`onSelect` 和 `onActivate` 等回调仍接收源行号，`scrollTo` 也使用行号。

### 页面增删和订阅

`PageBook` 的 `addPage(title, render)`、`removePage(index)` 和 `clearPages()` 维护同一份导航与绘制顺序。页号从 0 开始，按完整目录的叶子顺序计算，折叠分组不改变页号。移除前面的页会保留当前页及其交互状态。移除当前页后选取下一页，删除末页时选取前一页，清空后页号归 0。无效页号返回 `false`。

页面绘制回调可删除自身、追加页面或调用 `select(index)`。当前回调可以执行完，新页面在下一次布局绘制。`FramedPage` 的外框可实现 `void unbind() noexcept`，在内容解绑前断开借用和回调。

`window.events()` 在 UI 线程同步派发。请保存 `on<E>` 返回的订阅令牌。令牌重置、析构或通道清空都会取消尚未开始的调用。新订阅从下一次 `emit` 起生效。跨线程消息通过发送端投递，每轮先为全部窗口划定批次，显隐或关闭回调中的新投递留到下一轮。

### 停靠尺寸和工作区格式

`Mk::Embedded::right(320).limits(160, 560)` 将右侧面板的期望宽度设为 320，允许在 160 到 560 之间拖动。空间不足时框架优先为中央内容及其余面板保留最小尺寸。窗口缩小造成的临时压缩不会改写期望值。行列布局中某项达到上限后，余量会继续分给其他可扩展项。

拖到页签栏可以在同一组内排序，也可以把页签插入同一停靠区的另一个组。拖到内容区中央会合并，拖到内容区边缘会拆分。拖到停靠区外松开时，仅对登记了浮动动作的面板执行拖出。窗口页签由框架提供该动作，业务代码可用原句柄调用 `dock(Mk::Embedded::fill())` 停回。

`DockSpace::movePanel(id, leaf, before)` 的 `before` 是移动前目标组的插入位置，0 表示开头，页签总数表示末尾。省略该参数时跨组移动会追加到末尾。`addPanel` 返回的编号在这份布局内有效。`removePanel` 不会改变其他面板的编号，后续新增也不会复用已删除的编号。按创建顺序遍历时，给 `panelIdAt(position)` 传入从 0 到 `panelCount() - 1` 的位置，越界返回 -1。保存和恢复布局请使用 `configurePanel` 登记的唯一业务键。

工作区格式为 `MKUI_WORKSPACE 2`，包含停靠边界、显示器名、浮动矩形及页签分割树。第 1 版快照会被拒绝，当前布局保持不变。应用可以用 `saveWorkspace()` 重新保存。活动模态窗不能通过恢复操作停靠。若快照要在隐藏的内嵌分支或非活动页签内显示模态窗，整个恢复请求会被拒绝。

### 窗口消息和大列表

- 用 `window.watchFileDialog(dlg, callback)` 在打开对话框前绑定一次。`FileDialog::Result` 区分选择、取消与失败。详见[教程第 11 课](tutorials/lessons/lesson-11-file-dialog.md)。
- 静态网格和 `RuntimeGrid` 使用相同的等宽列，按分到的列宽计算换行高度。隐藏项不占用轨道。`SubWindow` 和 `ChildRegion` 的 `padding` 按轴取值，负数沿用主题值。
- 导航树在结构变化后重建索引，切换展开状态会跳过折叠分支。`pageTitle()` 返回借用的标题，跨结构修改保存时请复制为 `std::string`。
- `DataTable` 默认按数据源顺序显示，空的 `order` 表示原始顺序。点击表头依次切换升序、降序和取消排序。没有排序和自定义键时，首帧只取可见区数据。
- 传入数值显示或输入控件的格式应只包含一个与数值类型匹配的转换，例如 `%.2f%%`、`%04d`、`%lld`。动态宽度、多个转换和不匹配的格式会改用默认格式。
- `TextTable` 按最高的多行单元格统一行高。借用的数据原地修改后调用 `refreshRows()` 更新行高索引。`FnTable` 和 `Table` 不在测量时调用业务回调，较高的自定义内容请设置 `rowMinHeight`。
- 等高表格按可见区提交行。`VirtualList` 使用 `RowHeights` 时，修改视口之前的行高会补偿滚动偏移。外部高度索引更新后应请求一帧。
- [工作台](examples/workspace/main.cpp) 按版本合并进度，投递失败时记录目标和操作。任务服务保留最终结果，重新打开训练窗口时可以查询。工作台用虚拟列表显示最近 1000 条日志和已截断条数。

## 更新控件属性

挂载后在 UI 线程直接赋值。相等的值不会请求新帧。改变颜色或进度只需重绘，改变文案会重新测量，边距和间距还会影响布局。替换表格列、导航树或动态子项时，框架会更新相关结构并唤醒宿主。

```cpp
namespace ui = Mk::wg2;
title.text = "完成";
progress.value = 0.68f;
input.setText("文件名");

auto columns = table.columns.get();
columns.at(0).width = 120.0f;
table.columns = std::move(columns);

auto size = ui::sizeOf(title);
size.fixedH = 24.0f;
ui::setSizeOverrides(title, size);
auto style = ui::styleOf(title);
style.rounding = 4.0f;
ui::setStyle(title, style);
```

`get()`、下标和迭代器只提供只读访问。修改集合中的元素时先复制，改好后一次赋回。`setSizeOverrides` 和 `setStyle` 会替换整份覆盖设置。固定输入框的 `setText` 会截断过长的文本，比较时使用实际保存的内容。

`textFn`、`valueFn` 等动态文案提供者应保持无副作用，测量与绘制在同一布局周期复用取值。替换无法比较的捕获闭包会按变化处理。`onClick`、`onChange` 等事件回调可直接绑定。在布局描述末尾用 `.bind("status"_id, model.status)` 借用具名字段。外部修改该字段后调用 `control.invalidate()`。使用 `control.resource()` 读取指针，或用 `control.rebind(other)` 换绑。后台线程通过 `endpoint<Message>()` 或 `UiPoster` 投递，避免直接访问窗口对象。

## 构建

在 Windows x64 的 MSVC 开发终端中使用 CMake 4.5+ 和 Ninja。正式环境采用 SDL3 3.4.22 静态包、带 `glslc` 的 Vulkan SDK 和静态 CRT。设备需支持呈现栅栏扩展 `VK_EXT_swapchain_maintenance1`。构建测试程序还需要相同 CRT 的 GTest。

[源码预设](CMakePresets.json)和[独立示例预设](examples/CMakePresets.json)共用 [Release x64 配置](cmake/MkuiPresets.json)。两者均使用 C++23、`/MT` 和 16 路并行。下表路径均相对仓库根目录。

| 打开目录 | `default` 供 Visual Studio 使用 | `cli` 供命令行使用 | 链接对象 |
|---|---|---|---|
| 仓库根目录 | `out/build/release` | `build/release` | 当前源码生成的 `Mk::mkui` |
| `examples/` | `examples/out/build/release` | `build/examples` | 正式安装的 `Mk::mkui` |

在 Visual Studio 中打开相应目录并选择 `default`。从根目录使用命令行时，按需要选取目标。

```powershell
$b = "build/release"
cmake --preset cli
cmake --build --preset cli --target gallery mkui_workspace
cmake --build --preset cli --target mkui_workbench_pure mkui_workbench_connected
```

只需要库和应用时，可用 `cmake --preset cli -DBUILD_TESTING=OFF` 省去 GTest 和测试目标。默认配置会生成测试程序目标，运行测试另见[测试说明](test/README.md)。`MKUI_FRAME_STATS=1` 输出帧统计，`MKUI_FRAME_LIMIT` 可设置默认限帧值。

本机的 SDL3、Vulkan 和 GTest 目录写在预设中，可用 `-DSDL3_DIR=...`、`-DVulkan_ROOT=...`、`-DGTest_DIR=...` 覆盖。Debug 使用 `/MTd`，须使用独立目录和相同配置的依赖。

### 模块与智能提示

- 新建普通示例时，在 `examples/<名称>/` 下放置 `main.cpp`。该示例目录及子目录中的 `.cpp`、`.cppm`、`.ixx` 会自动加入目标。源码工程添加前缀 `mkui_`，独立工程直接使用目录名。`window_layout` 保留目标名 `window_layout_demo`。
- [工作台](examples/workbench/CMakeLists.txt)单独组织两个版本。`task.buttons` 和 `task.layout` 共用一份编译结果。`pure` 与 `connected` 分别编译自己的 `task.panel` 和 `workbench`，对应的冒烟入口复用该版本模块。
- MSVC 构建目标后，在该构建树的 `isense/<配置>/<目标>/` 中按模块名建立 IFC 硬链接。每个目标有独立的 `/ifcSearchDir`，同名模块不会互相覆盖。使用不支持硬链接的文件系统时，可配置 `-DMKUI_INTELLISENSE=OFF`。真实编译的模块依赖由 CMake 和 Ninja 维护。

## 安装与消费

根工程的 `default` 预设把安装内容暂存到 `out/install/release`，`cli` 预设暂存到 `build/sdk`。下列命令用 `--prefix` 指定正式安装位置，Gallery 单独安装。

```powershell
$prefix = "C:/Cpp_Libs/mt/lib/Release/mkui"
cmake --install $b --prefix $prefix
cmake --install $b --prefix $prefix --component Gallery
```

SDK 包含静态库、公开模块源、模块编译产物、CMake 导出目标和文档。`docs/` 中的设计与验收范围对应当前版本，示例与教程按同一接口编写。Gallery 单独安装到 `bin/gallery.exe`。消费工程指定 `mkui_DIR=$prefix/lib/cmake/mkui`、`SDL3_DIR` 和 `Vulkan_ROOT`，使用与生产方一致的 C++23 模块工具链及 CRT。

```cmake
cmake_minimum_required(VERSION 4.5)
project(demo LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
find_package(mkui CONFIG REQUIRED)
add_executable(demo main.cpp)
target_link_libraries(demo PRIVATE Mk::mkui)
```

业务源码只需导入公开模块，无需包含 Dear ImGui、SDL 或 Vulkan 的私有头文件。

[examples 工程](examples/CMakeLists.txt)和[教程工程](tutorials/CMakeLists.txt)共用仓库内的 `cmake/` 构建脚本。它们通过 `find_package(mkui)` 使用已安装的包。独立示例的预设直接指定 `C:/Cpp_Libs/mt/lib/Release/mkui/lib/cmake/mkui`。单独复制 [workbench 目录](examples/workbench/CMakeLists.txt) 也可使用上面的包路径自行配置。

```powershell
Push-Location examples
cmake --preset cli
cmake --build --preset cli --target chain_counter modular_counter workspace hello_modules window_layout_demo workbench_pure workbench_connected
Pop-Location
```

工作台的导航、编辑器、属性和日志按四边及中央区域布局。属性和波形可以浮动或停回。点“模型训练”再点“训练参数”可打开模态子窗口。独立监视器有自己的顶层窗口，关闭工作台后仍可单独关闭监视器。“记住布局”只在本次会话中保留快照。

## 模块结构

| 模块 / 分区 | 内容 | 源文件 |
|---|---|---|
| `mkui` | 主接口（重导出全部分区） | `imgui_mk/modules/mkui.cppm` |
| `mkui:types` | 值类型：`Vec2/Vec4/Color32`、`FixedString/Id`、`Size/Rect/Policy`、`Key/ColorSlot/…` 标志位、`Chrome` 状态槽 | `imgui_mk/modules/types.cppm` |
| `mkui:backend` | 唯一接触原生渲染后端的接口层（框架类型入/出；实现全部在 `src/backend_*.cpp`） | `imgui_mk/modules/backend.cppm` |
| `mkui:style` | `Theme`、字体/纹理句柄、颜色工具 | `imgui_mk/modules/style.cppm` |
| `mkui:widget` | 控件协议 `StaticWidget`、`drawWidget/layout`、`Canvas`、度量/命中测试、几何缓存 | `imgui_mk/modules/widget.cppm` |
| `mkui:layout` | `VBox/HBox/Grid/Wrap/Overlay`、`AnyWidget/RuntimeList/RuntimeTabs/RuntimeGrid`、原生作用域容器 | `imgui_mk/modules/layout.cppm` |
| `mkui:controls` | 控件全集（原子/输入/显示/容器/复合/停靠，分为 6 个物理分区） | `imgui_mk/modules/controls_*.cppm` |
| `mkui:builder` | `Mk::ui` 布局描述、组件工厂、页面组合和资源借用 | `imgui_mk/modules/builder.cppm` |
| `mkui:engine` | `Mk::engine()`、窗口代次、类型化句柄和消息端点 | `imgui_mk/modules/engine.cppm` |
| `mkui:events` | `EventBus` / `ThemeChanged` | `imgui_mk/modules/events.cppm` |
| `mkui:window` | `Mk::View<T>`、窗口装配、投递队列和工作区快照 | `imgui_mk/modules/window.cppm` |
| `mkui:window_layout` | 窗口级内容布局引擎（直接子项登记/分行列/叠放/锚点/裁剪/绘制） | `imgui_mk/modules/window_layout.cppm` |
| `mkui:util` | `mk::string<N>`、i18n、动效、平台集成（资源管理器/剪贴板） | `imgui_mk/modules/util.cppm` |
