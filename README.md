# MKUI

MKUI 是基于 Dear ImGui 的 C++23 界面库。业务程序使用 `import mkui;`。SDL3 在 UI 线程处理窗口和输入，Vulkan 在渲染线程消费帧快照。内嵌窗共享宿主，浮动窗拥有独立原生窗口。

[设计与接口](docs/mkui-design.md) · [验收范围](docs/mkui-acceptance.md) · [计数器](examples/chain_counter/main.cpp) · [分模块计数器](examples/modular_counter/counter_ui.cppm) · [工作台](examples/workspace/main.cpp) · [窗口布局](examples/window_layout/main.cpp) · [Gallery](apps/gallery/README.md) · [教程](tutorials/README.md) · [测试](test/README.md)

## 使用

```cpp
import std;
import mkui;

namespace CounterUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            label("value"_id, "0"),
            button("add"_id, "增加"));
    }
    using View = decltype(layout())::View;
}

struct Counter {
    int count{};
    CounterUI::View window;

    explicit Counter(Mk::window& w) : window(w.mountLayout(CounterUI::layout())) {
        using namespace Mk::ui;
        window["add"_id].onClick([this] { increment(); });
    }

    void increment() {
        using namespace Mk::ui;
        window["value"_id].text = std::to_string(++count);
    }
};

int main() {
    auto& app = Mk::engine();
    auto counter = app.create<Counter>("计数器", 480, 300);
    counter.show();
    return app.run();
}
```

引擎持有逻辑窗口，窗口持有每次 `mountLayout` 创建的控件树。屏幕保存 `View`，各成员函数都可通过 `window["value"_id]` 访问控件。编译器逐层检查路径和类型。把复杂界面拆成多个 C++ 模块的完整例子见[分模块计数器](examples/modular_counter/)。

`window.slot()` 返回位置句柄，可交给 `setPlacement`、`replaceLayout` 和 `removeLayout`。替换保留位置，返回绑定到新内容的视图。旧视图的 `valid()` 变为 `false`。替换前用 `weak()` 保存的节点引用此后调用 `get()` 会返回空。同一窗口可以挂载多项，示例见[工具栏、编辑区和状态栏](examples/window_layout/main.cpp)。

## 多窗口和链式布局

- 用 `parent.createChild<Panel>("属性", Mk::Embedded::right(320))` 创建侧栏，或用 `Mk::Floating().size(480, 320).center()` 创建浮动子窗口。显式调用 `show()`。`floatOut()` 和 `dock()` 在帧边界切换宿主，窗口句柄保持有效。
- 弹出内嵌面板时，原面板在新宿主准备期间继续更新。可通过 `getWindow()->embedded()` 判断是否已完成切换。新宿主准备失败会保留原布局。切换完成时间取决于驱动，避免用固定帧数判断。
- 在本窗口的帧回调里调用 `restoreLayout()` 时，新位置和尺寸在下次绘制前生效，多次请求取最后一次。
- `onCloseRequest` 可返回 `Close`、`Hide` 或 `Reject`。`onClosing` 在控件解绑前执行。`engine().quit()` 先收集所有顶层窗口的决定。
- 仅在 UI 线程借用 `handle.get()` 和 `handle.getWindow()`。工作线程使用提前取得的 `handle.endpoint<Message>()` 投递消息。队列满或关闭时应检查投递结果。高频进度的合并方式见工作台。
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

`textFn`、`valueFn` 等动态文案提供者应保持无副作用，测量与绘制在同一布局周期复用取值。替换无法比较的捕获闭包会按变化处理。`onClick`、`onChange` 等事件回调可直接绑定。创建描述时用 `.borrow(state)` 借用模型，挂载后用 `control.resource()` 读取，或用 `control.rebind(other)` 换绑。修改指针所指的模型时，请由业务事件更新对应属性，或在使用动态提供者时由 UI 线程调用所属窗口的 `requestFrame()`。后台线程通过 `endpoint<Message>()` 或 `UiPoster` 投递，避免直接访问窗口对象。

## 构建

在 Windows x64 的 MSVC 开发终端中使用 CMake 4.5+ 和 Ninja。以下示例使用 Release、静态 CRT、SDL3 3.4.22 静态包和提供 glslc 的 Vulkan SDK。Release 和 Debug 消费工程分别使用对应配置的 SDK 和依赖，两个配置安装到各自目录。设备需支持呈现栅栏扩展 `VK_EXT_swapchain_maintenance1`。测试目标还需要同一运行库的 GTest 包。

```powershell
# SDL3_DIR 和 GTest_DIR 指向对应包的 CMake 配置目录，VULKAN_SDK 指向 SDK 根目录。
$b = "build/msvc-vulkan-release"
cmake -S . -B $b -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSDL3_DIR=$env:SDL3_DIR" "-DVulkan_ROOT=$env:VULKAN_SDK" -DBUILD_TESTING=ON "-DGTest_DIR=$env:GTest_DIR"
cmake --build $b --target gallery mkui_workspace mkui_chain_counter mkui_modular_counter mkui_hello_modules mkui_window_layout_demo unit_tests
```

只构建库和示例时可设 `-DBUILD_TESTING=OFF`，省去 GTest 和 `unit_tests`。`MKUI_FRAME_STATS=1` 输出帧统计，`MKUI_FRAME_LIMIT` 可设置默认限帧值。

## 安装与消费

```powershell
$prefix = Join-Path $PWD "build/sdk"
cmake --install $b --prefix $prefix
cmake --install $b --prefix $prefix --component Gallery
```

SDK 包含静态库、公开模块源、模块编译产物、CMake 导出目标和文档。`docs/` 中的设计与验收范围对应当前版本，历史设计、审查与桌面验收记录集中在 `docs/archive/`。Gallery 单独安装到 `bin/gallery.exe`。消费工程指定 `mkui_DIR=$prefix/lib/cmake/mkui`、`SDL3_DIR` 和 `Vulkan_ROOT`，使用与生产方一致的 C++23 模块工具链及 CRT。

```cmake
cmake_minimum_required(VERSION 4.5)
project(demo LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
find_package(mkui CONFIG REQUIRED)
add_executable(demo main.cpp)
target_link_libraries(demo PRIVATE Mk::mkui)
```

[教程工程](tutorials/CMakeLists.txt) 演示独立消费。公开模块使用框架类型，业务源码无需包含 Dear ImGui、SDL 或 Vulkan 的私有头文件。

[examples 工程](examples/CMakeLists.txt)与源码工程共用示例清单。单独构建时，五个示例只链接已安装的 `Mk::mkui`。

```powershell
$e = "build/examples-vulkan-release"
cmake -S examples -B $e -G Ninja -DCMAKE_BUILD_TYPE=Release "-Dmkui_DIR=$prefix/lib/cmake/mkui" "-DSDL3_DIR=$env:SDL3_DIR" "-DVulkan_ROOT=$env:VULKAN_SDK"
cmake --build $e --target chain_counter modular_counter workspace hello_modules window_layout_demo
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
| `mkui:window` | 引擎管理的 `Mk::window`、挂载、投递队列和工作区快照 | `imgui_mk/modules/window.cppm` |
| `mkui:window_layout` | 窗口级内容布局引擎（直接子项登记/分行列/叠放/锚点/裁剪/绘制） | `imgui_mk/modules/window_layout.cppm` |
| `mkui:util` | `mk::string<N>`、i18n、动效、平台集成（资源管理器/剪贴板） | `imgui_mk/modules/util.cppm` |
