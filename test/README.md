# wg2 测试体系（一个文件 = 一个验证点，内含多个用例）

组织方式（C++23 模块）：
- **一个 `.cpp` 只负责一个验证点**（一个控件族 / 一个容器 / 一类行为），文件名即主题；
- 每个用例文件是模块 `mkui_tests` 的实现单元：
  `module; #include <gtest/gtest.h>` + `module mkui_tests;` + `import std; import mkui; import mkui_test_support;`；
- 文件内可以有多个 `TEST`，分别覆盖这个点的不同角度（如 VBox 的堆叠、边距、固定高度、裁剪、hint）；
- 公共夹具是模块 `mkui_test_support`（`test/modules/mkui_test_support.cppm` + `test/src/mkui_test_support_impl.cpp`）：
  离线 ImGui 上下文 `wg2test::Harness`、位置探针 `RectProbe`/`CaptureProbe`、选项表 `kItems`、
  引擎假窗口（`LoopWindow`/`BroadcastWindow`/`MinimalWindow`）、UTF-8 校验；
- 用例对象的 GoogleTest 静态注册随实现单元直接编入 `unit_tests` 可执行文件。

## 第 0 层：基础类型

| 文件 | 用例 | 验证点 |
|---|---|---|
| `wg2_core_test.cpp` | 3 | 基础类型：编译期字符串 ID、字符串路径访问、尺寸策略 |

## 第一层：单个组件

| 文件 | 用例 | 验证点 |
|---|---|---|
| `wg2_components_basic_test.cpp` | 3 |  |
| `wg2_components_input_test.cpp` | 1 |  |
| `wg2_components_display_test.cpp` | 1 |  |
| `wg2_components_color_test.cpp` | 1 |  |
| `wg2_components_decorator_test.cpp` | 1 |  |
| `wg2_components_menu_popup_test.cpp` | 2 |  |
| `wg2_components_table_test.cpp` | 2 |  |
| `wg2_popup_tab_test.cpp` | 10 | 弹窗/页签：模态关闭指针、按钮页签条（点击切页、当前页可见性、关闭通知、同名页签隔离、前导/尾巴按钮、关闭钮、覆盖项一致性）、运行时页签 |
| `wg2_components_text_ellipsis_test.cpp` | 2 |  |

## 第二层：布局组合

| 文件 | 用例 | 验证点 |
|---|---|---|
| `wg2_layout_vbox_test.cpp` | 5 |  |
| `wg2_layout_hbox_test.cpp` | 3 |  |
| `wg2_layout_grid_wrap_test.cpp` | 4 |  |
| `wg2_layout_nested_test.cpp` | 9 | 嵌套容器（SubWindow 内边距、TabBar 页签条行高/内容行位置/填满型内容高度、Collapsing/Tree 缩进、Offset/Indent）；含 TabBar 放在侧边导航旁窄列的坐标回归 |

## 第三层：消息循环

| 文件 | 用例 | 验证点 |
|---|---|---|
| `wg2_loop_input_test.cpp` | 3 |  |
| `wg2_loop_frame_test.cpp` | 4 |  |

## 第四层：组件间通信

| 文件 | 用例 | 验证点 |
|---|---|---|
| `wg2_comm_binding_test.cpp` | 3 |  |
| `wg2_comm_dynamic_test.cpp` | 5 |  |
| `wg2_comm_engine_test.cpp` | 9 |  |

## 其它模块

| 文件 | 用例 | 验证点 |
|---|---|---|
| `mk_string_test.cpp` | 17 | `mk::string`（`mkui:util`）的构造 / 拷贝 / 赋值 / 容量边界 |

## 运行

构建消费者要求 CMake 4.5+、Ninja、与产出方一致的 MSVC 工具集与 CRT
（模块 BMI 不可跨工具集复用）。测试目标在根工程里构建：

```bash
cmake --build out/build/x64-Release --target unit_tests --parallel 12
out\build\x64-Release\test\unit_tests.exe --gtest_filter=Wg2Layout.*   # 只跑某一层
ctest --test-dir out/build/x64-Release/test -R Wg2                       # 按层跑
ctest --test-dir out/build/x64-Release/test                              # 全部（smoke + unit_tests + 6 个分层过滤项）
```

## 覆盖情况

**结构性覆盖（已验证）**：wg2 公开控件/容器共 **59 个类型全部被测试引用并绘制**，动态容器与引擎层 API 也都有对应用例。

**行覆盖率**：本机没有可用的覆盖率工具（无 OpenCppCoverage / llvm-cov / gcov；VS 自带的 `CodeCoverage.exe` 已是停用壳）。装好工具后可直接量：

```powershell
# 方案 A：OpenCppCoverage
OpenCppCoverage --sources ...\imgui_mk\modules ...\imgui_mk\src --export_type=html:cov -- out\build\x64-Release\test\unit_tests.exe

# 方案 B：clang-cl + llvm-cov
cmake -S . -B out/build/cov -G Ninja -DCMAKE_BUILD_TYPE=Debug ^
      -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_C_COMPILER=clang-cl ^
      -DCMAKE_CXX_FLAGS="-fprofile-instr-generate -fcoverage-mapping" ^
      -DCMAKE_EXE_LINKER_FLAGS="-fprofile-instr-generate"
cmake --build out/build/cov --target unit_tests
set LLVM_PROFILE_FILE=cov\wg2-%p.profraw
out\build\cov\test\unit_tests.exe
llvm-profdata merge -sparse cov\*.profraw -o cov\wg2.profdata
llvm-cov report out\build\cov\test\unit_tests.exe -instr-profile=cov\wg2.profdata -sources imgui_mk\modules
```

**已知不可离线覆盖**（需真实 GL/窗口/用户交互）：`mkui:style` 的真实纹理上传/字体图集、`mkui:window` 的真实窗口与 DPI 字号自适应、`FileDialog` 打开后的交互、`mkui<WindowT>::run()` 的真实窗口循环（用假窗口类型覆盖了调度逻辑）。