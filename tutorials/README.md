# mkui 教学课程

面向 C++ 开发者的 mkui 系统化教学：从第一个窗口到 wg2 控件层，共 14 课（第 00–13 课）+ 2 附录。
每课 = 一篇细读文档 + 一个可运行的配套模块（`modules/lessonNN.cppm`，源内
注释标注了对应文档章节号，如 `// §2.3`），两者对照着读。

每个业务窗口实现无参 `layout()`。`Mk::Window<T>` 自动注册，`Mk::View<T> window` 在 `init()` 和其他成员中访问本窗控件。参见[成员视图](lessons/lesson-03-oop-widget-tree.md)、[分模块计数器](../examples/modular_counter/counter_window.cppm)和[同一面板的三种业务](../examples/workbench/connected/workbench.cppm)。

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
| 00 | [lesson-00](lessons/lesson-00-setup-first-window.md) | `modules/lesson00.cppm` | `tutorial00` | 环境搭建、最小窗口、创建与挂载 |
| 01 | [lesson-01](lessons/lesson-01-window-lifecycle.md) | `modules/lesson01.cppm` | `tutorial01` | 窗口关闭语义、否决回调、真销毁 |
| 02 | [lesson-02](lessons/lesson-02-immediate-mode.md) | `modules/lesson02.cppm` | `tutorial02` | 立即模式模型、每帧回调用途 |
| 03 | [lesson-03](lessons/lesson-03-oop-widget-tree.md) | `modules/lesson03.cppm` | `tutorial03` | wg2 编译期树、setVisibleFn 整组显隐、RuntimeList 墓碑增删 |
| 04 | [lesson-04](lessons/lesson-04-functional-core.md) | `modules/lesson04.cppm` | `tutorial04` | wg2 原子控件、指针绑定、valueFn 拉取 |
| 05 | [lesson-05](lessons/lesson-05-combinators.md) | `modules/lesson05.cppm` | `tutorial05` | enabled / 显隐 / ItemWidth / 装饰件嵌套 |
| 06 | [lesson-06](lessons/lesson-06-widget-catalog.md) | `modules/lesson06.cppm` | `tutorial06` | 输入/显示/颜色/表格/树/页签/弹窗 全 API 巡礼 |
| 07 | [lesson-07](lessons/lesson-07-layout.md) | `modules/lesson07.cppm` | `tutorial07` | VBox/HBox/Grid/Wrap/Overlay、fixed/stretch、Offset |
| 08 | [lesson-08](lessons/lesson-08-theme-adaptive.md) | `modules/lesson08.cppm` | `tutorial08` | Theme、字号自适应、DPI、运行时换肤 |
| 09 | [lesson-09](lessons/lesson-09-multi-window.md) | `modules/lesson09.cppm` | `tutorial09` | 主窗口 + 检查器、父窗口 ID、共享状态、关闭时隐藏 |
| 10 | [lesson-10](lessons/lesson-10-bridges.md) | `modules/lesson10.cppm` | `tutorial10` | RuntimeList 异构项、AnyWidget 类型擦除 |
| 11 | [lesson-11](lessons/lesson-11-file-dialog.md) | `modules/lesson11.cppm` | `tutorial11` | 异步文件对话框（结果投递到所属窗口） |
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

教程工程复用仓库内 `cmake/` 的构建脚本，通过 `find_package(mkui CONFIG REQUIRED)` 使用已安装的 SDK。先按[根目录说明](../README.md#安装与消费)构建并安装。以下命令在仓库根目录的 x64 MSVC 开发终端中执行。

```powershell
$t = "build/tutorials"
cmake -S tutorials -B $t -G Ninja -DCMAKE_BUILD_TYPE=Release -Dmkui_DIR=C:/Cpp_Libs/mt/lib/Release/mkui/lib/cmake/mkui -DSDL3_DIR=C:/Cpp_Libs/mt/lib/Release/SDL3/cmake -DVulkan_ROOT=C:/VulkanSDK/1.4.363.1
cmake --build $t --target tutorial00
& "$t/tutorial00.exe"
```

构建脚本按 `src/tutorialNN_*.cpp` 发现入口，每个入口只编入同编号的 `modules/lessonNN.cppm`。每课对应一个独立程序，目标名为 `tutorial00` 至 `tutorial13` 以及 `tutorial99`。部署和调试时要使用相同版本的模块、静态库和运行库。

## 文档与代码的对应

每课的完整代码在 `modules/lessonNN.cppm`。文档片段侧重一个操作，省略的成员、模型和入口可对照对应模块。常用接口见[附录 A](lessons/appendix-a-api-reference.md)，生命周期、输入与布局问题见[附录 B](lessons/appendix-b-pitfalls.md)。窗口所有权和跨模块绑定的完整约定见[框架设计](../docs/mkui-design.md#builder)。
