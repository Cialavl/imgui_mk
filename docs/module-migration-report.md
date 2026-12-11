# C++23 命名模块迁移报告（实施状态）

> 依据 [imgui-header-refactor.md](imgui-header-refactor.md) 与
> [module-migration-cookbook.md](module-migration-cookbook.md) 实施。
> 结论日期：2026-12-11。验证环境：Windows、MSVC 19.52（工具集 v14.52）、CMake 4.5.1、Ninja。

## 1. 结果摘要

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

## 2. 目录与分区落地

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
    window.cppm               mkui:window    window(pimpl)/mkui<> 引擎/MainWindow/UiContext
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

### 依赖方向（单向）

`types → backend → style → widget → layout → controls_* → events/window → util`

公开模块只导入标准库和其它公开分区；CMake 的「公开模块不得依赖私有源提供的模块」检查在
配置阶段强制这条规则（实测会直接报 `requires the :xxx module which is provided by a private source`）。

## 3. 关键实现机制

### 3.1 后端接口层（`mkui:backend`）

- 所有原生入口以**框架类型**重新声明（`Vec2/Vec4/Color32/ColorHandle/Key/ColorSlot/*Flags`），
  实现分散在 `src/backend_core|draw|widgets|scope|input.cpp`，在那里做
  `static_cast` 级别的标志位映射与字符串适配。
- 接口分区的 inline 模板直接调用 `backend::Xxx(...)`；这些声明不导出但**可被模板实例化引用**
  （模块可达性），消费方 `import mkui` 后实例化模板仍能链接到库内符号（已由探针与 gallery/教程验证）。
- 分区内部的少量原生缺口（如 draw list 画贴图、带关闭按钮的折叠头、Win32 文件对话框）
  用「非导出 `namespace Mk::wg2::detail` 声明 + 同名实现单元」补齐，避免撑大公共后端。

### 3.2 公开 API 类型替换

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

### 3.3 CMake

- 根工程 `cmake_minimum_required(VERSION 4.5)`、强制 Ninja（`import std` 只支持 Ninja）、
  `CMAKE_CXX_STANDARD 23`；`imgui_mk` 目标用 `PUBLIC FILE_SET api TYPE CXX_MODULES BASE_DIRS modules`
  列出全部接口单元，`CXX_SCAN_FOR_MODULES ON`、`EXPORT_NAME mkui`。
- 安装：`install(TARGETS imgui_mk ... FILE_SET api DESTINATION share/mkui/modules)` +
  `install(EXPORT mkuiTargets ... CXX_MODULES_DIRECTORY modules)`；`imgui/glad` 只导库与链接关系，
  不再导出 `INTERFACE_INCLUDE_DIRECTORIES`。
- `mkuiConfig.cmake` 统一强制消费方静态 CRT（/MT、/MTd），并 `find_dependency(glfw3)`。

## 4. 与方案批次的对照

| 方案批次 | 状态 | 说明 |
|---|---|---|
| 1. 构建入口与基础接口 | ✅ | 模块基线、`mkui` 主接口、`mkui:types`、文件集与安装导出全部落地 |
| 2. 第一条完整控件路径 | ✅ | Button/Label 从编译期 Id + lambda 回调到库内绘制全通（smoke/loop 测试覆盖） |
| 3. 窗口与资源 | ✅ | window/引擎/主题/字体/纹理/事件同批迁移；共享句柄、每窗口上下文、关闭顺序、DPI 自适应保留 |
| 4. 控件全集与后端 | ✅（后端策略有偏差，见 §5） | 布局/动态容器/输入/表格/多选/自绘/拖放全部迁移；原生类型不出现在公开签名 |
| 5. 所有消费端 | ✅ | gallery/15 课教程/夹具/207 用例/基准全部切模块 |
| 6. 发布切换 | ✅ | SDK 只含模块源码 + 库 + CMake 元数据 + 文档；外部工程 `find_package(mkui)` 验证通过 |

## 5. 与方案的偏差（有意取舍）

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
4. **窗口引擎 `mkui<WindowT>` 与 `MainWindow` 保持接口分区内的 inline 模板**；`window::Impl` 已收窄为
   pimpl 窄操作（render/shouldClose/close/visible/minimized/needsFrame/frameLimitSeconds/fontSize/
   requestTheme/requestRescale/activateContext/context/…）。测试用假窗口仍靠 `if constexpr (requires …)`
   在编译期走最小契约分支——与方案「先定义窄操作，再隐藏原生状态」一致。
5. **公开 API 的少量签名变化**（消费方需要知道）：
   - `WidgetStyle::font`：`std::optional<ImFont*>` → `std::optional<FontHandle>`；
   - `Label::textColor`：`int`（ImGuiCol 索引）→ `std::optional<ColorSlot>`；
   - `InvisibleButton::flags`、`TabBar::flags` 等改框架标志位类型与常量命名空间；
   - `MainWindow/window::addShortcut(ImGuiKey,…)` → `addShortcut(Key,…)`；
   - `setExtraGlyphs` 接收 `std::span<const Glyph>`；`window::getHandle()` 移除（改 `nativeWindowHandle()`）；
   - `applyTheme(ctx, theme)` → `applyTheme(theme)`。
6. **MSVC 编译器问题规避**：在「类模板的静态成员函数模板」中对推导类型参数直接写
   `if constexpr (requires { tab.open; })` 会被 MSVC 19.52 错误求值为 false（同一判据放到
   命名空间作用域的命名 concept 里结果为 true）。`controls_container` 的 `closeButtonWidth`
   因此改用命名 concept；新增类似探测时请沿用此写法（见该文件注释）。

## 6. 验证证据（可复现命令）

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

## 7. 已知限制 / 后续可做

1. `imgui/`、`glad/` 仍按源码随仓库编译；若要做「真·vendor 模块」，建议先把 imgui 的宏与内联声明
   拆成 `imgui_macros.h` + 接口单元，并同步修改仓库内 imgui 源文件的 include（升级 ImGui 时需重做）。
2. 控件绘制仍在接口内联模板中；若未来要减小 BMI 体积，可按方案 §3 把原子的 draw/hint 抽成
   `detail::drawXxx` 实现单元函数（每条路径已有测试覆盖，可分批做）。
3. 跨工具集分发仍是源码级（消费方自行生成 BMI），符合方案「`.ifc` 不作为跨工具集分发契约」。
4. 未做真实多显示器/DPI 场景的自动化验证（window_impl 已通过 gallery 启动冒烟与符号闭包检查）。
