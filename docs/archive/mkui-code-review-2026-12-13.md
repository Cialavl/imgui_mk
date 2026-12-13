# MKUI 代码审查记录 · 2026-12-13

> 本文保留审查当时的问题、代码与行号。部分实现随后已修改。维护时请对照[当前设计](../mkui-design.md)和[验收范围](../mkui-acceptance.md)核实。

| 项 | 内容 |
|---|---|
| 审查对象 | `<repo>`（MKUI：基于 Dear ImGui 1.93.1 的 C++23 界面库） |
| 审查时间 | 2026-12-13 19:00–19:35（Asia/Shanghai） |
| 代码快照 | 未提交工作树。审查期间另一会话仍在改动：`window_impl.cpp` / `renderer_vulkan.cpp` / `vulkan_swapchain.cpp` 的 mtime 为 19:14:59，`build/accept-gap0.log` 为 19:15:09。**行号以 19:15 快照为准，可能已漂移**；关键结论均附代码原文 |
| 审查范围 | 19 个模块分区（`imgui_mk/modules`）、`imgui_mk/src` 全部实现、根与子工程 CMake、安装导出、`examples/`、`tutorials/`、`apps/gallery/`、`test/` |
| 方法 | 逐文件整篇阅读 → 交叉引用核对（模块声明 ↔ 实现 ↔ 测试）→ 只读实测（安装树、构建目录、构建日志、与上游 1.93.1 tarball 逐文件对比） |
| 未做 | 未构建、未运行测试；未修改任何源码。本文件为新增文档 |

---

## 0. 严重度定义与统计

| 级别 | 定义 | 数量 |
|---|---|---|
| **P0** | 功能完全失效或必然崩溃，用户可稳定复现 | 1 |
| **P1** | 高概率数据错误、崩溃、挂死，或构建/安装/测试体系失效 | 11 |
| **P2** | 特定条件下错误、状态不一致、可观测的性能问题、CI 不稳定 | 33 |
| **P3** | 健壮性、可维护性、文档与卫生问题 | 27 |

说明：同一根因的多个表现合并为一条；「待确认」条目单列在附录 B。

---

## 1. P0

### P0-1 单选按钮恒为选中，且从不回写业务变量

**位置**：`imgui_mk/src/backend_widgets.cpp:125-128`；使用点 `imgui_mk/modules/controls_input.cppm:582`、`:604-609`

**证据**：

```cpp
// backend_widgets.cpp
bool RadioButtonPtr(std::string_view label, bool* value) {
    std::string l(label);
    return ImGui::RadioButton(l.c_str(), value);   // bool* -> bool 隐式转换
}
```

本轮 vendored 的 ImGui 1.93.1 只有两个重载（`imgui/include/imgui.h:653-654`）：

```cpp
IMGUI_API bool RadioButton(const char* label, bool active);
IMGUI_API bool RadioButton(const char* label, int* v, int v_button);
```

`bool*` 经标准布尔转换匹配第一个重载，**永远传 `true`，且从不写回 `*value`**：

```cpp
// controls_input.cppm:604-609  RadioGroup::draw
for (int i = 0; i < count; ++i) {
    bool sel = (i == *current);
    if (backend::RadioButtonPtr(items[i], &sel)) *current = i;   // sel 被忽略
}
```

**表现与影响**：`RadioGroup` 的所有选项同时显示为「已选中」；`RadioButton<...>::draw`（:582）永远显示选中且永远不写回业务变量。点击仍会改 `*current`，所以是「点哪项视觉都不变」的错乱。编译零告警，属于静默换重载。

---

## 2. P1

### P1-1 行键校验在 `draw` 内抛异常，破坏了 ImGui 的 ID/样式栈

**位置**：`imgui_mk/modules/controls_composite.cppm:812`、`:930`；`imgui_mk/modules/types.cppm:978-983`

**证据**：

```cpp
// types.cppm  RowProjection::sync
if (count < 0 || (!keys.empty() && keys.size() != std::size_t(count)) ||
    (order && order->size() != std::size_t(count)))
    throw std::invalid_argument("MKUI: row key/order count mismatch");
```

```cpp
// controls_composite.cppm  VirtualList::draw
void draw(const Rect& r) {
    rows_.sync(rowCount, rowKeys);      // 每帧无条件调用
```

```cpp
// controls_composite.cppm  Table::draw
ensureOrder();
rows_.sync(rowCount, rowKeys, &order);
```

**表现与影响**：Immediate-mode 下「先更新 `rowCount`、再更新 `rowKeys`」是常态，必然有一帧不匹配。异常从 `draw` 穿出（`widget.cppm` 的 `drawWidget` 没有 try/catch）后，`PopID()`、`EndDisabled()`、`PopStyleColor()`、`EndChild()` 全部被跳过：本帧余下所有控件的 ID 与样式栈整体错位，随后表现为断言、悬停/点击错项；异常还会一路冒到 `WindowLoop::run`。

### P1-2 `StyleScope` 对空字体句柄也会 PopFont，字体栈失衡

**位置**：`imgui_mk/src/widget_support.cpp:223-227`、`:266-270`；`imgui_mk/src/backend_draw.cpp:130-133`

**证据**：

```cpp
StyleScope::StyleScope(const WidgetStyle& s) {
    if (s.font) { backend::PushFont(*s.font); fontPushed_ = true; }   // 无条件置位
    ...
}
StyleScope::~StyleScope() {
    if (fontPushed_) backend::PopFont();
    ...
}
```

```cpp
void PushFont(FontHandle font) {
    ImFont* f = static_cast<ImFont*>(font.native);
    if (f) ImGui::PushFont(f, f->LegacySize);   // 空句柄是 no-op
}
```

**表现与影响**：`WidgetStyle::font` 是 `std::optional<FontHandle>`。只要调用方写了 `style.font = FontHandle{}`，或引用了一个已被 `clearFonts()` / 换上下文清理掉的字体，就会「少压一次、多弹一次」，把父级字体弹掉：Debug 下是 `PopFont` 断言，Release 下是本帧后续控件字体错乱。同文件 `FontScope` 的写法（`if (font.native) { ... }`）与本处不一致，说明这是漏改。

### P1-3 `requestFrame()` 不能跨线程，但被按异步接口使用

**位置**：`imgui_mk/src/window_impl.cpp:456-460`；`imgui_mk/modules/types.cppm:773-782`；`imgui_mk/modules/window.cppm:380-382`

**证据**：

```cpp
// window.cppm —— 注释：应用层在异步任务完成、定时器到期等「非输入引起的变化」后调用它
void requestFrame() { if (m_Impl) m_Impl->wake(); }
```

```cpp
// window_impl.cpp
void wake() {
    m_NeedsRedraw = true;                                        // bool，无同步
    m_KeepAliveUntil = wg2::backend::Now() + kKeepAliveSeconds;  // double，可撕裂
    if (m_Dock && parent() && visible()) host()->wake();         // visible() 调 SDL_GetWindowFlags
}
```

```cpp
// types.cppm
inline thread_local int g_FrameRequests = 0;
inline void requestFrame() { ++g_FrameRequests; }
```

**表现与影响**：UI 线程在 `needsFrame()` 里无同步读 `m_NeedsRedraw` / `m_KeepAliveUntil`；工作线程写就是数据竞争，且 `wake()` 会间接调用 SDL。`wg2::requestFrame()` 写的是线程局部计数器，工作线程写完 UI 线程永远读不到——续帧请求被静默丢弃。项目已有 `UiPoster`/`post()` 这条跨线程通道，但 `requestFrame` 没有同等约束。

### P1-4 present 失败也登记 outstanding，surface lost 后窗口永久无法 idle

**位置**：`imgui_mk/src/vulkan_swapchain.cpp:283-289`、`:35-37`、`:291-310`；`imgui_mk/src/renderer_vulkan.cpp:144-166`、`:279-295`

**证据**：

```cpp
status = d.calls.present(d.present, &present);
frame.presented = seconds();
if (status == VK_SUCCESS || status == VK_SUBOPTIMAL_KHR || status == VK_ERROR_OUT_OF_DATE_KHR
    || status == VK_ERROR_SURFACE_LOST_KHR) image.outstanding = true;   // 失败也置位
```

`Chain::done()` 要求每张 image 的 present fence 已 signal；`Target::idle()` 的返回条件包含 `(!active || active->done())`；调度线程在 drain 时必须等到 `idle()` 才 `target.reset()` 并推进到 `SurfaceLost`；而 `releaseRenderer(wait=true)` 无超时地等待 `State::Released`。

**表现与影响**：一旦驱动对未真正入队的 present 不置位 fence（`VK_ERROR_SURFACE_LOST_KHR` 下 surface 已销毁，本就无从完成），`idle()` 永假 → `close()` 永远返回 false → `WindowLoop::run` 的 `while (!m_Windows.empty())` 永不退出，进程只能强杀。

### P1-5 动态字体图集每次更新都整图快照 + 新建 VkImage

**位置**：`imgui_mk/src/frame_packet.cpp:53-72`；`imgui_mk/src/vulkan_recorder.cpp:61-63`

**证据**：

```cpp
case ImTextureStatus_WantCreate:
case ImTextureStatus_WantUpdates: {
    auto pixels = snapshot(*tex, ++next);      // 全图 Width*Height*4 拷贝
    frame.textureBytes += pixels->rgba.size();
    current.erase(tex->TexID);
    current.emplace(next, std::move(pixels));
    tex->SetTexID(next);
}
```

```cpp
auto staging = std::make_shared<Buffer>(d);
staging->create(pixels.rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
...
check(d.calls.createImage(d.handle, &info, nullptr, &image));   // 每次新 image
```

**表现与影响**：ImGui 1.92+ 的动态图集在「新字形按需栅格化」阶段几乎每帧产生 `WantUpdates`。按 2048×2048 图集估算：单次约 16 MB 拷贝 + 一次全新 VkImage/显存分配，60fps 单窗口约 1 GB/s 的 PCIe 回传，旧 image 还要等 fence 回收。

### P1-6 顶层 `ctest` 找不到任何用例（静默通过）

**位置**：根 `CMakeLists.txt:47`；`test/CMakeLists.txt:6`

**证据（实测）**：构建目录下递归只有一份 `CTestTestfile.cmake`：

```text
build/msvc-vulkan-release/test/CTestTestfile.cmake
```

`enable_testing()` 只在 `test/` 子目录生效，不会向上生成。

**表现与影响**：在构建根跑 `ctest` 输出 `No tests were found` 并以 0 退出——CI 里等于「测试永远绿」。

### P1-7 安装包只有 Release，却给 Debug 消费方设 `/MTd`

**位置**：`cmake/mkuiConfig.cmake.in:9-17`；安装树 `lib/cmake/mkui/mkuiTargets-release.cmake`

**证据（实测）**：安装包配置只有 `mkuiTargets-release.cmake`（`IMPORTED_LOCATION_RELEASE .../lib/imgui_mk.lib`），没有任何 Debug 配置；库按 `/MT` 编译。而 config 在消费方未显式设置时：

```cmake
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING ... FORCE)
```

**表现与影响**：Debug 消费方被设成 `/MTd`，CMake 又把 Release 配置映射给 Debug → 链接期 `LNK2038: RuntimeLibrary 不匹配（MT_StaticRelease vs MTd_StaticDebug）`。README 的示例写恒 `/MT`，与包内行为互相矛盾。

### P1-8 导出物绑定生产机 build 目录，包不可移植

**位置**：`imgui_mk/CMakeLists.txt:57`（`target_include_directories(imgui_mk PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")`）

**证据（实测安装树 `mkuiTargets.cmake`）**：

```cmake
IMPORTED_CXX_MODULES_INCLUDE_DIRECTORIES "<repo>/build/msvc-vulkan-release/imgui_mk"
IMPORTED_CXX_MODULES_COMPILE_OPTIONS "/Zc:preprocessor;/utf-8;/DNOMINMAX;/D_USE_MATH_DEFINES;/EHsc;/bigobj;/utf-8;/Zc:preprocessor;/DNOMINMAX;/D_USE_MATH_DEFINES"
```

**表现与影响**：该目录只服务于 shader 生成的 `ui.vert.inc` / `ui.frag.inc`（`src/vulkan_recorder.cpp` 引用），消费方只编译 `.cppm` 并不需要它；换机器或删 `build/` 后该路径不存在。第二行还暴露编译选项重复叠加。

### P1-9 `Selectable` 在流式上下文拿到负尺寸

**位置**：`imgui_mk/modules/controls_display.cppm:164-171`

**证据**：

```cpp
const Vec2 sp = backend::Style().itemSpacing;
const Vec2 cp = backend::GetCursorPos();
...
if (backend::Selectable(name, selected ? *selected : false, flags, Vec2(r.w - sp.x, r.h - sp.y))) {
```

`drawFlow`（`widget.cppm:334-339`）传入的是 `Rect{0,0,0,0}`，于是宽高恒为 `(-sp.x, -sp.y)`。

**表现与影响**：ImGui `Selectable` 用 `size_arg.x != 0 ? size_arg.x : label_size.x`，负值原样进 `ItemSize`：行高算成 0/负、光标几乎不前进，多个 Selectable 叠在同一行并向上偏移一两个像素。

### P1-10 关闭停靠页签只摘节点不删面板，孤儿面板永久驻留

**位置**：`imgui_mk/modules/controls_dock.cppm:358-364`、`:401-406`、`:564`

**证据**：

```cpp
if (backend::SmallButton("x")) close_ = panels_[id];   // 标记关闭
...
closePanel(leafOf(id), id);
```

`closePanel()` 只做 `detach(nodes_[leaf], panelId)` + `collapseEmpty()`，从不 `panels_.erase`（只有 `removePanel` 会）。

**表现与影响**：`panelCount()` 仍计入该面板；`serialize()` 要求每个面板有唯一 key，却不会写进任何叶子，导致下次 `restoreWorkspace` 的 `deserialize(text, requireAll=true)` 必然失败；该面板也无法再被 dock 回来。

### P1-11 WIN32 下把真实桌面/GPU 用例无条件注册进 CTest

**位置**：`test/CMakeLists.txt:112-115`

**证据**：

```cmake
if(WIN32)
    add_test(NAME Wg2PostNative COMMAND unit_tests --gtest_filter=Wg2PostNative.*:Wg2Acceptance.*)
    set_tests_properties(Wg2PostNative PROPERTIES TIMEOUT 30 LABELS integration)
endif()
```

**表现与影响**：

* `test/README.md:40` 明写「桌面交互组不进入默认 CTest」，与实现矛盾；
* `Wg2Acceptance.*` 全组没有能力探测；有 `GTEST_SKIP` 的 `Wg2Desktop.*` 反而不在这个 filter 里；
* 无 Vulkan 设备时 `Mk::engine().create<T>()` 直接抛 `runtime_error("window or renderer initialization failed")`（`engine.cppm:86`），用例是异常失败而不是 skip；
* `Wg2PostNative` 还依赖 `ShowWindow(SW_MINIMIZE)`、`SendMessageW(WM_CLOSE)`、`SDL_GetKeyboardFocus()` 等真实桌面行为。

---

## 3. P2 — 按模块分组

### 3.1 渲染 / 线程

| ID | 位置 | 问题 |
|---|---|---|
| P2-R1 | `vulkan_swapchain.cpp:174-179` | 先 `retired.push_back(std::move(active))` 再 `vkCreateSwapchainKHR`：创建失败则 `active == nullptr`、`rebuild == true`，一次瞬时失败被升级为 `State::Failed` 并关窗 |
| P2-R2 | `vulkan_device.cpp:20-27,61-69,97` | 硬依赖 `VK_EXT_swapchain_maintenance1`，缺失直接抛异常 → `createRenderer` 返回 null → 整窗不可用（MoltenVK、部分旧驱动/虚拟 GPU）；present fence 只用于延迟销毁与背压 |
| P2-R3 | `vulkan_swapchain.cpp:68-76` | 格式回退无条件取 `supportedFormats.front()`：表面只提供 10bit/HDR 色彩空间时静默按错的 colorSpace 建链，颜色/亮度明显错误 |
| P2-R4 | `vulkan_swapchain.cpp:158` | `minImageCount = max(2, caps.minImageCount)` 未 clamp 到非 0 的 `maxImageCount`（违反 spec） |
| P2-R5 | `vulkan_recorder.cpp:303` | `textures.at(draw.texture->version)` 缺项抛 `out_of_range` → 窗口 `Failed` |
| P2-R6 | `renderer_vulkan.cpp:14-32,279-295` + `window_registry.cpp:14-21` | `Scheduler` 与 `EngineCore` 都是函数内 static，退出时 `Scheduler` 先析构；`~EngineCore` 里 `releaseRenderer(wait=true)` 等待一个已死线程 → 仍有窗口未关时进程退出挂死 |
| P2-R7 | `renderer_vulkan.cpp:144-156` | drain 每 2ms 重试 `idle()`，而 `resize` 每次做 3 次驱动枚举 → 等 fence/等尺寸时约 500Hz 的驱动查询热循环 |
| P2-R8 | `vulkan_swapchain.cpp:313-324` | `~Target` 无条件销毁 `pass`/pool/semaphore/fence；`init()` 中途抛异常时这些仍是 0（销毁空句柄） |
| P2-R9 | `platform_sdl3.cpp:24-26` | `blocked` 窗口把 `SDL_EVENT_WINDOW_CLOSE_REQUESTED` 一起丢弃：模态期间父窗口点 X/Alt+F4 完全无反应、无日志、也不进 `decide()` |
| P2-R10 | `platform_sdl3.cpp:113` | `static_cast<int>(ceil(seconds*1000))` 溢出：传 `1e6` 秒得到负值，SDL3 语义是「无限等待」→ 事件循环卡死 |

### 3.2 布局 / 控件

| ID | 位置 | 问题 |
|---|---|---|
| P2-L1 | `layout.cppm:663-680` | `Grid::hint` 只累加第一行子项宽度；后续行更宽时自然宽度偏小，进 VBox/HBox 后按窄列绘制、横向溢出 |
| P2-L2 | `layout.cppm:1518-1541` vs `:1562-1586` | `RuntimeGrid::hint` 用 `avail.w` 逐格测量，`draw` 用 `colW` 再测一次：需要换行的文本两处高度不同 → 行高错、内容被裁 |
| P2-L3 | `layout.cppm:911-935` | `Overlay` 子项用 `widgetChrome(child).visible` 而不是 `shown()`：`setVisibleFn` 隐藏的子项仍被测量（高度多留空洞），与 `collectItems`/`drawWidget` 口径不一致 |
| P2-L4 | `layout.cppm:1213-1252` | `RuntimeList`/`RuntimeGrid` 中隐藏项仍计入 `hint`/`draw` 的占位（只跳过绘制）；静态容器是「隐藏不占位」，两套语义 |
| P2-L5 | `controls_input.cppm:101,146,204` | 绑定 `onChange` 时每帧 `const std::string previous = c_str()`：无编辑也整段复制 |
| P2-L6 | `controls_composite.cppm:536-539,593-595,664-667` | 表格 `hint` 是固定公式，忽略 `rowMinHeight`/`cellPadding`/多行单元格；表格实际更高 → 覆盖下一个控件 |
| P2-L7 | `controls_composite.cppm:121-160`；`controls_container.cppm:56-97` | `Tree`/`SubWindow` 的 `hint` 给子项传外层 `avail`，`draw` 传剩余高度；依赖 avail 的子项（VirtualList/Spacer/ChildRegion）测量与分配不一致，容器总高算错 |
| P2-L8 | `controls_container.cppm:46,79-80,105` | 只判 `padding.x >= 0` 就压整份 `Vec2`：设 `{8, -1}` 会把 `-1` 内边距压进 ImGui → 内容区起点越过上边框 |
| P2-L9 | `controls_container.cppm:56-71` vs `:79` | `ChildRegion` 的 `hint` 用主题 padding、`draw` 用自定义 padding；且 `ChildBorderSize == 0` 时 ImGui 强制 `(0,0)` → `padding` 属性被接受却无效果，而 hint 仍预留高度 |
| P2-L10 | `controls_container.cppm:960-984` | `NavTree` 缓存节点裸指针并用节点地址当 ImGui ID：`roots` 重分配后所有行 ID 变化（输入/导航状态丢失），`pageTitle()` 返回的 `c_str()` 悬垂 |
| P2-L11 | `controls_dock.cppm:150-157` | `removePanel` 靠「大于 id 的减一」维护编号：应用保存的 `int panel` 在任意删除后静默指向别的面板 |
| P2-L12 | `controls_composite.cppm:944-947` | 每列都加 `DefaultSort`：ImGui 首帧 fallback 到第一列升序，`rebuildOrder` 立即全量取 `cell(row,0)`，用户也回不到原始顺序 |

### 3.3 后端 / 资源

| ID | 位置 | 问题 |
|---|---|---|
| P2-B1 | `fonts.cpp:56-85` + `window_impl.cpp:94-98` | `fontGlyphRanges()` 每次调用 `clear()+push_back`，但 `data()` 被 `ImFontConfig::GlyphRanges` 长期持有；`setExtraGlyphs` 后扩容会让旧指针悬垂，动态图集按需栅格化时读它 |
| P2-B2 | `backend_core.cpp:166` | `SetClipboardText(string_view)` 传 `.data()` 给 C 字符串接口：非零结尾视图越界读 |
| P2-B3 | `texture.cpp:112` | `clearTextures()` 只清表不删纹理：`owned` 占位纹理与其槽位泄漏 |
| P2-B4 | `texture.cpp:73-76` | `defaultTexture()` 创建失败也写入 store，此后永久返回空句柄，`Image` 退化成字体图集 |
| P2-B5 | `models.cpp:68` | `apply()` 先解引用 `io` 再判空：Release 下 `EndMultiSelect()` 返回 NULL 会空指针崩溃 |

### 3.4 构建 / 测试 / 示例

| ID | 位置 | 问题 |
|---|---|---|
| P2-C1 | `test/CMakeLists.txt:108-111` | per-suite 列表漏了 `Wg2P0..P5`/`Wg2Nav`/`MkString` 等真实 suite；filter 匹配不到时 gtest 返回 0，改名后 CI 静默绿；聚合用例又把这些重复跑一遍 |
| P2-C2 | `test/README.md:56-104` | 用例数与实际严重不符（`wg2_core_test.cpp` 写 3、实际 34；`comm_dynamic` 写 5、实际 13；多行验证点为空） |
| P2-C3 | `examples/CMakeLists.txt:11-14` vs 根 `CMakeLists.txt:50-63` | 双份维护示例清单，且漏 `hello_modules`/`window_layout`；缺 Ninja 守卫（`tutorials/CMakeLists.txt:20-22` 有） |
| P2-C4 | `examples/chain_counter/main.cpp:113-137` | smoke 每帧新建窗口，并把栈上 `CounterModel` 的引用挂到仍存活的控件上（悬垂捕获） |
| P2-C5 | `examples/workspace/main.cpp:331-340` | 5 处 `(void)post(...)` 丢弃 `[[nodiscard]]`，与 README「应检查投递结果」相反 |
| P2-C6 | `.gitignore:18`；`tutorials/CMakePresets.json:10-17` | `*json` 把 presets 忽略了；preset 里的 `MKUI_ROOT` 无人消费 → `cmake --preset default` 必然 `find_package(mkui)` 失败 |

---

## 4. P3 — 健壮性、可维护性、文档与卫生

### 4.1 控件 / 布局

| ID | 位置 | 问题 |
|---|---|---|
| P3-1 | `controls_atoms.cppm:148-150` | `Separator::hint` 比原生 Separator 高整整一个 frame；同文件 `Rule::hint` 才是对的口径 |
| P3-2 | `controls_atoms.cppm:82-89` | `Button::hint` 加了 `itemInnerSpacing*2`，而 `ImGui::Button` 自动宽度只含 `FramePadding*2` → 测量比实际宽 |
| P3-3 | `controls_atoms.cppm:175-178` | `InvisibleButton` 忽略布局矩形，`setFixedSize` 只改 `r` 不改命中区（`Button` 已用 `drawSizeAuthority` 处理） |
| P3-4 | `controls_display.cppm:239-266` | `Image` 直接写 draw list、不提交 item，而 `drawWidget` 之后无条件 `captureItemState` → `itemStateOf(image)` 拿到的是上一个控件 |
| P3-5 | `controls_display.cppm:394-396` | 用户 `floatFormat` 直接拼进 `snprintf` 格式串：含 `%s`/`%n` 即 UB |
| P3-6 | `controls_container.cppm:1405` | `Spinner`/`ToastHost` 每帧无条件 `requestFrame()`（含不可见时），事件驱动宿主空闲功耗高 |
| P3-7 | `controls_dock.cppm:331-337` | DockSpace 用主视口而非父窗口内容矩形裁剪自身，多视口/滚动时被截短甚至静默不画 |
| P3-8 | `widget_support.cpp:113-134` | `ellipsize` 二分里 `data[mid]` 可能读到 `data[size()]`（对 `string_view` 越界）；`avail < "..."` 时仍拼省略号 |

### 4.2 后端 / 资源 / 线程

| ID | 位置 | 问题 |
|---|---|---|
| P3-9 | `backend_widgets.cpp:54-56` | `TextUnformattedRange` 不校验 `begin <= end <= size` |
| P3-10 | `backend_items.cpp:26-29` | hover 隔离栈是进程级 static、不绑 context；未配对时会把别的窗口的 `HoveredId` 恢复过来 |
| P3-11 | `style.cpp:150` | `popTheme()` 用魔法数 `27/3` 配平，任何增删都会静默失衡 |
| P3-12 | `native_texture.h:83-88` | `resolve()` 对失效句柄回退字体图集：`Image` 会画出整张字形图集而不是占位图 |
| P3-13 | `window_impl.cpp:1590-1598` | `presentMode()` 在宿主 renderer 为空时解引用 |
| P3-14 | `platform_sdl3.cpp:92-97` | `--windows` 无下溢保护；重复 Release 会让后续 acquire 永远跳过 `SDL_InitSubSystem` |
| P3-15 | `window_registry.cpp:14-21` | `~EngineCore` 忽略 `close()` 返回值，不会重试；与 P2-R6 同源 |
| P3-16 | `window_impl.cpp:1008` | `drawContent` 每帧拷贝 `m_Children`（`shared_ptr` 数组） |
| P3-17 | `window.cppm:535-544` | 任一窗口进入关闭流程时 `waitForEvents` 立即 `poll()` 忙轮询，直到 `finishClose()` 成功（多帧） |
| P3-18 | `window_impl.cpp:796-799` | `std::erase_if(m_FileWatchers, ...)` 的谓词会执行用户侧轮询函数；当前只投递队列，但容器在遍历中被回调间接修改的风险仍在 |
| P3-19 | `window_impl.cpp:1795-1798` | `show()` 用 `hooks().released` 判「已关闭」，错误信息却是 `show after creation`，语义与提示都不准确 |

### 4.3 示例 / 测试 / 仓库

| ID | 位置 | 问题 |
|---|---|---|
| P3-20 | `apps/gallery/modules/gallery_pages.cppm:63-67` | `(root.current + delta % n + n) % n` 运算符优先级错，`|delta| >= n` 或 `pageCount()` 改 `size_t` 后即跳错页 |
| P3-21 | `apps/gallery/modules/gallery_app.cppm:49-56` | 主题菜单每次发全新默认主题，丢掉第 26 页调好的强调色/字号，与 README 声明矛盾 |
| P3-22 | `apps/gallery/modules/gallery_smoke.cppm:119-126` | 帧号硬编码（`frame == count + 12`），并把「回调没跑到」当退出成功 |
| P3-23 | `test/wg2_native_acceptance_test.cpp:430-436,483-497` | `findSDL(...)` 结果未 `ASSERT_TRUE` 就解引用，创建失败时是段错误而非测试失败 |
| P3-24 | `test/smoke.cpp:61` | `check(found != nullptr || list.size() == 1, ...)` 恒真（`add` 之后 size 必为 1） |
| P3-25 | 根 `CMakeLists.txt:57,62`；`apps/gallery/CMakeLists.txt:20`；`test/CMakeLists.txt:80,93,105`；`tutorials/CMakeLists.txt:57` | `CXX_SCAN_FOR_MODULES ON` 全部冗余（CMP0155 NEW 下 C++20+ 源默认扫描），易误导 |
| P3-26 | 仓库根 `imgui.ini` | 已提交的 ImGui 设置文件；而 `io.IniFilename = nullptr` 根本不读它 |
| P3-27 | 安装树 `docs/` | 安装包里的文档仍是旧目录布局（`docs/migration/*`、`docs/wg2/*`），与当前 `CMakeLists.txt` 的安装清单不一致，提示安装包是旧快照 |

---

## 5. 架构层面的问题

### 5.1 两套布局引擎，规则已经开始分叉

`window_layout.cppm` 的 `TrackCache` / `EdgeBudget` / `takeEdge` 与 `layout.cppm` 的 `solveRow` / `collectItems` 各算各的。窗口直接子项与静态容器对「隐藏是否占位」「交叉轴覆盖」「avail 如何下传」的规则已经不一致（P2-L3、P2-L4、P2-L7）。每增加一种容器都要同时改两处，行为差异已经出现在产物里。

### 5.2 「尺寸权威」是隐式契约

控件自己决定 `draw(r)` 是否按 `r` 铺满（`detail::drawSizeAuthority()` 线程局部变量）。同一份 `r` 对 `Label`/`Button`/`InvisibleButton` 含义不同：`InvisibleButton` 直接漏了（P3-3），`Button::hint` 与实际尺寸也不一致（P3-2）。协议里没有「hint 必须等于实际提交的 item 尺寸」这一约束。

### 5.3 每窗口一个 ImGuiContext，但大量全局单例按 context 手工分表

`textures` / `retiredTextures` / `defaultTextureStore` / `monoProviders` / `generations` / `hoverStack` / `textureDomain` 全是模块级变量，靠「调用时 `ImGui::GetCurrentContext()` 作键」维持隔离，漏一处就是跨窗口串味或泄漏（P3-10、P2-B3 已经是实例）。

上游对这条路线有明确警告（`imgui/src/imgui_impl_sdl3.cpp:139-142`）：

```text
// Backend data stored in io.BackendPlatformUserData to allow support for multiple Dear ImGui contexts
// It is STRONGLY preferred that you use docking branch with multi-viewports
// (== single Dear ImGui context + multiple windows) instead of multiple Dear ImGui contexts.
// FIXME: multi-context support is not well tested and probably dysfunctional in this backend.
// FIXME: some shared resources (mouse cursor shape, gamepad) are mishandled when using multi-context.
```

MKUI 的「每窗口独立上下文」正好踩在这条 FIXME 上：光标形状、鼠标捕获、gamepad 都是进程级资源。`newSDLFrame` 里用 `ImGuiConfigFlags_NoMouseCursorChange`、`SetMouseCaptureMode(Disabled)` 打补丁，说明该冲突已经出现过。

### 5.4 后端是 250+ 个自由函数的扁平接口

`backend.cppm` 直接把 ImGui 的立即模式语义暴露给整个框架（`Begin*/End*` 配对、`IsItem*` 必须在 item 之后）。后果：无法替换后端、无法做替身测试；上游改签名时所有分区一起改；「配对」只靠人工纪律，`StyleScope` 的字体栈失衡（P1-2）就是这类问题的直接产物。

### 5.5 每帧字符串拷贝

`backend_widgets.cpp` / `backend_scope.cpp` 的每个入口都 `std::string l(label)`；页签/按钮/菜单 N 项时每帧 2N 次堆分配。动态字体图集与事件驱动渲染本来就是为「稳态零分配」做的，这里明显欠账。

### 5.6 draw 路径没有异常安全约定

`RowProjection::sync`（P1-1）、`Property` 赋值校验、用户回调都可能抛；`drawWidget` / `layout` / `WindowLoop::run` 都没有兜底，任何一处抛出都会留下半开的 ImGui 栈。

### 5.7 依赖 ImGui 内部 API，且升级未提交

代码广泛使用 `GImGui`、`ImDrawList::_VtxCurrentIdx`/`PrimWriteVtx`、`ImTextureData`、`RegisterUserTexture`、`style.FontSizeBase/FontScaleMain`、`ImFont::LegacySize`、`ItemSize/ItemAdd` 等内部接口。

本轮 `imgui/` 已从 1.92.9b 整体升级到 **1.93.1**（与 `build/imgui-1.93.1/` 的上游 tarball 逐文件一致，说明是整包升级而非本地魔改），但该升级尚未提交，README/设计文档仍按 1.92 描述。

---

## 附录 A：验证记录

| 结论 | 命令 / 证据 |
|---|---|
| 顶层没有 CTest 文件 | `Get-ChildItem build/msvc-vulkan-release -Recurse -Filter CTestTestfile.cmake` → 只有 `test/CTestTestfile.cmake` |
| 安装包只有 Release | `Get-ChildItem $prefix\lib\cmake\mkui` → 只有 `mkuiTargets-release.cmake` |
| 导出含生产机路径 | `Select-String mkuiTargets.cmake -Pattern IMPORTED_CXX_MODULES_INCLUDE_DIRECTORIES` → `<repo>/build/...` |
| RadioButton 重载 | `imgui/include/imgui.h:653-654` 只有 `bool` 与 `int*` 两个版本 |
| ImGui 版本一致 | `Compare-Object imgui/include/imgui.h build/imgui-1.93.1/imgui.h` → identical（`imgui.cpp`/`imgui_draw.cpp`/`imgui_widgets.cpp`/`imgui_tables.cpp`/`imgui_internal.h`/`imconfig.h`/`imstb_truetype.h` 同样 identical） |
| 源码仍在变动 | `Get-ChildItem imgui_mk/src -Recurse | Sort LastWriteTime` → `renderer_vulkan.cpp` / `vulkan_swapchain.cpp` / `window_impl.cpp` 为 19:14:59 |

## 附录 B：待确认项

1. **present 失败时驱动是否置位 fence**：Vulkan 规范对 `VK_EXT_swapchain_maintenance1` 的 present fence 在失败路径的语义需要按目标驱动实测；「无超时等待」这一事实不受影响（P1-4）。
2. **`IMPORTED_CXX_MODULES_INCLUDE_DIRECTORIES` 指向不存在路径时**，消费方是配置期报错还是仅扫描期警告，取决于 CMake 4.5 的具体行为；P1-8 的可移植性问题不受影响。
3. **多上下文 + SDL3 后端**：上游注释明确「multi-context 未充分测试、可能不正常」，光标/gamepad 是进程级资源，需要「两个窗口同时悬停/拖拽」的回归测试确认现状。
4. **`ImGuiTextFilter::InputBuf` 的固定容量与中文输入**：`SearchFilter::preview()` 直接构造 `std::string(InputBuf)`，超长输入会被静默截断。
5. **`Chrome` 拷贝构造复制 `cold->cache`**：`DockSpace` 的拷贝走这条路径，理论上可能按旧 `origin` 回放几何缓存（边缘场景）。

---

*本文件为只读审查产物；所有行号基于 2026-12-13 19:15 的工作树快照。*
