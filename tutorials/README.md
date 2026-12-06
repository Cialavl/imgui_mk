# mkui 教学课程

面向 C++ 开发者的 mkui 系统化教学：从第一个窗口到 wg2 新控件层，共 13 课 + 2 附录。
每课 = 一篇细读文档 + 一个可运行的配套程序 `src/tutorialNN_*.cpp`（源内
注释标注了对应文档章节号，如 `// §2.3`），两者对照着读。

## 学习路径

```
基础篇                          控件篇                    应用篇
00 环境与第一个窗口  ──►  03 wg 模板对象树  ──►  07 布局系统     ──►  09 多窗口编程
01 窗口生命周期       │   04 wg 原子控件       08 主题与自适应     │   10 桥接与动态树
02 立即模式           ├─► 05 组合与装饰件                        ├─► 11 异步文件对话框
                      │   06 控件目录巡礼                        └─► 12 扩展你自己的控件
```

## 课程目录

| 课 | 文档 | 配套程序 | 你将学到 |
|---|---|---|---|
| 00 | [lesson-00](lessons/lesson-00-setup-first-window.md) | `tutorial00_first_window` | 环境搭建、最小窗口、构造即注册 |
| 01 | [lesson-01](lessons/lesson-01-window-lifecycle.md) | `tutorial01_lifecycle` | 窗口关闭语义、否决回调、真销毁 |
| 02 | [lesson-02](lessons/lesson-02-immediate-mode.md) | `tutorial02_immediate` | 立即模式模型、每帧回调用途 |
| 03 | [lesson-03](lessons/lesson-03-oop-widget-tree.md) | `tutorial03_oop_tree` | wg2 编译期树、When 整组显隐、RuntimeList 墓碑增删 |
| 04 | [lesson-04](lessons/lesson-04-functional-core.md) | `tutorial04_functional` | wg2 原子控件、指针绑定、valueFn 拉取 |
| 05 | [lesson-05](lessons/lesson-05-combinators.md) | `tutorial05_combinators` | enabled / When / ItemWidth / 装饰件嵌套 |
| 06 | [lesson-06](lessons/lesson-06-widget-catalog.md) | `tutorial06_catalog` | 输入/显示/颜色/表格/树/页签/弹窗 全 API 巡礼 |
| 07 | [lesson-07](lessons/lesson-07-layout.md) | `tutorial07_layout` | VBox/HBox/Grid/Wrap/Overlay、fixed/stretch、Offset |
| 08 | [lesson-08](lessons/lesson-08-theme-adaptive.md) | `tutorial08_theme` | Theme、字号重烘焙、DPI、运行时换肤 |
| 09 | [lesson-09](lessons/lesson-09-multi-window.md) | `tutorial09_multiwindow` | 主窗口 + 检查器、mountChild、共享状态、X 只隐藏 |
| 10 | [lesson-10](lessons/lesson-10-bridges.md) | `tutorial10_bridges` | RuntimeList 异构项、AnyWidget 类型擦除 |
| 11 | [lesson-11](lessons/lesson-11-file-dialog.md) | `tutorial11_filedialog` | 异步文件对话框（watchFileDialog 每帧 poll） |
| 12 | [lesson-12](lessons/lesson-12-custom-widgets.md) | `tutorial12_custom` | 自定义 StaticWidget 控件、复合控件 |
| 13 | [lesson-13](lessons/lesson-13-wg2.md) | `tutorial13_wg2` | wg2 静态树、字符串路径、RuntimeList opt-in |
| 附A | [appendix-a](lessons/appendix-a-api-reference.md) | — | API 速查表 |
| 附B | [appendix-b](lessons/appendix-b-pitfalls.md) | — | 常见陷阱 FAQ（踩坑实录） |

> 说明：第 03–99 课的示例程序已全部迁移到 `Mk::wg2`，可直接构建运行；
> 少数课程的讲解文字仍在补写 wg2 版本（示例代码为准）。

## 构建与运行

本目录是**独立工程**，通过 `find_package(mkui)` 使用已安装的 mkui 包（默认 `C:/Cpp_Libs/mt/lib/Release/mkui`），
不再需要放在 imgui_mk 源码树里。

前置条件：

- CMake 3.25+、MSVC（C++23）、Ninja；
- 已安装 mkui 包（在 imgui_mk 仓库里执行）：
  `cmake --install out/build/x64-release --prefix C:/Cpp_Libs/mt/lib/Release/mkui`
- glfw3 / Assimp 由环境提供，`mkuiConfig.cmake` 会自动 `find_dependency`。

依赖位置在 `CMakeLists.txt` 里有默认值（`MKUI_ROOT` / `GLFW3_ROOT` / `ASSIMP_ROOT`，可用 `-D` 覆盖），
所以直接配置即可；也提供了 `CMakePresets.json`，Visual Studio 打开文件夹会自动套用。

```bash
# 方式一：预设（VS 也是用这个）
cmake --preset default && cmake --build --preset default
build\release\tutorial13_wg2.exe

# 方式二：手工配置
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\tutorial13_wg2.exe
```

> 第 03–12 与 99 课仍使用已移除的 `Mk::wg` 兼容层，CMake 会自动跳过（源码里出现 `Mk::wg::` 即跳过）；
> 迁移到 `wg2` 后即可恢复构建。
