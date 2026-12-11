# mkui 教学课程

面向 C++ 开发者的 mkui 系统化教学：从第一个窗口到 wg2 控件层，共 14 课（第 00–13 课）+ 2 附录。
每课 = 一篇细读文档 + 一个可运行的配套模块（`modules/lessonNN.cppm`，源内
注释标注了对应文档章节号，如 `// §2.3`），两者对照着读。

## 学习路径

```text
基础篇                          控件篇                    应用篇
00 环境与第一个窗口  ──►  03 wg2 静态对象树  ──►  07 布局系统     ──►  09 多窗口编程
01 窗口生命周期       │   04 wg2 原子控件       08 主题与自适应     │   10 桥接与动态树
02 立即模式           ├─► 05 组合与装饰件                        ├─► 11 异步文件对话框
                      │   06 控件目录巡礼                        └─► 12 扩展你自己的控件
```

## 课程目录

| 课 | 文档 | 配套模块 | 可执行目标 | 你将学到 |
|---|---|---|---|---|
| 00 | [lesson-00](lessons/lesson-00-setup-first-window.md) | `modules/lesson00.cppm` | `tutorial00` | 环境搭建、最小窗口、构造即注册 |
| 01 | [lesson-01](lessons/lesson-01-window-lifecycle.md) | `modules/lesson01.cppm` | `tutorial01` | 窗口关闭语义、否决回调、真销毁 |
| 02 | [lesson-02](lessons/lesson-02-immediate-mode.md) | `modules/lesson02.cppm` | `tutorial02` | 立即模式模型、每帧回调用途 |
| 03 | [lesson-03](lessons/lesson-03-oop-widget-tree.md) | `modules/lesson03.cppm` | `tutorial03` | wg2 编译期树、setVisibleFn 整组显隐、RuntimeList 墓碑增删 |
| 04 | [lesson-04](lessons/lesson-04-functional-core.md) | `modules/lesson04.cppm` | `tutorial04` | wg2 原子控件、指针绑定、valueFn 拉取 |
| 05 | [lesson-05](lessons/lesson-05-combinators.md) | `modules/lesson05.cppm` | `tutorial05` | enabled / 显隐 / ItemWidth / 装饰件嵌套 |
| 06 | [lesson-06](lessons/lesson-06-widget-catalog.md) | `modules/lesson06.cppm` | `tutorial06` | 输入/显示/颜色/表格/树/页签/弹窗 全 API 巡礼 |
| 07 | [lesson-07](lessons/lesson-07-layout.md) | `modules/lesson07.cppm` | `tutorial07` | VBox/HBox/Grid/Wrap/Overlay、fixed/stretch、Offset |
| 08 | [lesson-08](lessons/lesson-08-theme-adaptive.md) | `modules/lesson08.cppm` | `tutorial08` | Theme、字号自适应、DPI、运行时换肤 |
| 09 | [lesson-09](lessons/lesson-09-multi-window.md) | `modules/lesson09.cppm` | `tutorial09` | 主窗口 + 检查器、mountChild、共享状态、X 只隐藏 |
| 10 | [lesson-10](lessons/lesson-10-bridges.md) | `modules/lesson10.cppm` | `tutorial10` | RuntimeList 异构项、AnyWidget 类型擦除 |
| 11 | [lesson-11](lessons/lesson-11-file-dialog.md) | `modules/lesson11.cppm` | `tutorial11` | 异步文件对话框（watchFileDialog 每帧 poll） |
| 12 | [lesson-12](lessons/lesson-12-custom-widgets.md) | `modules/lesson12.cppm` | `tutorial12` | 自定义 StaticWidget 控件、复合控件 |
| 13 | [lesson-13](lessons/lesson-13-wg2.md) | `modules/lesson13.cppm` | `tutorial13` | wg2 静态树、字符串路径、RuntimeList opt-in |
| 附A | [appendix-a](lessons/appendix-a-api-reference.md) | — | — | API 速查表 |
| 附B | [appendix-b](lessons/appendix-b-pitfalls.md) | — | — | 常见陷阱 FAQ（踩坑实录） |
| 99 | —（诊断面板） | `modules/lesson99.cppm` | `tutorial99` | 运行环境/窗口状态自检 |

> 模块化约定：每课的**业务代码**在 `modules/lessonNN.cppm`（接口单元，
> `export module mkui_tutorial.lessonNN;` + `export int run()`）；
> `src/tutorialNN_*.cpp` 只是普通启动翻译单元：
> `import std; import mkui_tutorial.lessonNN; int main() { return run(); }`。
> 应用代码统一 `import std;` + `import mkui;`，不再使用预处理包含。

## 构建与运行

本目录是**独立工程**，通过 `find_package(mkui)` 使用已安装的 mkui 包（默认
`C:/Cpp_Libs/mt/lib/Release/mkui`），不再需要放在 imgui_mk 源码树里。

前置条件：

- **CMake 4.5+、Ninja、MSVC（C++23，`CXX_SCAN_FOR_MODULES`）**；
  消费方与产出方必须是同一工具集、同一 CRT 配置（默认 /MT）；
- 已安装 mkui 包（在 imgui_mk 仓库里执行）：
  `cmake --install out/build/x64-Release --prefix C:/Cpp_Libs/mt/lib/Release/mkui`
- glfw3 / Assimp 由环境提供，`mkuiConfig.cmake` 会自动 `find_dependency`。

依赖位置在 `CMakeLists.txt` 里有默认值（`MKUI_ROOT` / `GLFW3_ROOT` / `ASSIMP_ROOT`，
可用 `-D` 覆盖），所以直接配置即可；也提供了 `CMakePresets.json`
（Visual Studio 打开文件夹会自动套用 Ninja 预设）：

```bash
# 方式一：预设（VS 也是用这个）
cmake --preset default
cmake --build build/release

# 方式二：手工配置
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release

# 运行任意一课（每课一个可执行：tutorial00 … tutorial13 / tutorial99）
build\release\tutorial13.exe
build\release\tutorial99.exe
```

> 增量构建单课：`cmake --build build/release --target tutorial00 --parallel 12`。
> 模块接口的编译缓存（BMI）由 CMake 按 `CXX_SCAN_FOR_MODULES` 管理；
> 改动 `modules/lessonNN.cppm` 后重跑同一条构建命令即可。

## 文档与代码的对应

- 文档里的代码块是**讲解用的节选**，完整可运行代码以 `modules/lessonNN.cppm` 为准；
- 文档标注的 `§N.M` 与模块源码里的 `// §N.M` 注释一一对应；
- 文档中的 API 速查、旧接口 → 新接口映射见 [附录 A](lessons/appendix-a-api-reference.md)
  与 `docs/module-migration-cookbook.md`。