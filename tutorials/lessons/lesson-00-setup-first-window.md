# 第 00 课：环境与第一个窗口

配套程序：`modules/lesson00.cppm`（业务模块）+`src/tutorial00_first_window.cpp`（普通启动 TU）。
可执行目标是 `tutorial00`，构建运行它，再回来读本文。

```bash
# 首次：配置（CMake 4.5+ / Ninja；默认从 C:/Cpp_Libs/mt/lib/Release/mkui 找已安装的 mkui 包）
cmake --preset default

# 构建本课（每课一个可执行：tutorial00 … tutorial13、tutorial99）
cmake --build build/release --target tutorial00 --parallel 12

# 运行
build\release\tutorial00.exe
```

## §0.1 mkui 是什么

mkui 是 C++23 的 GUI 库，封装 ImGui（Dear ImGui 1.92.9b）+ GLFW + OpenGL：

- **ImGui** 负责控件绘制与交互（立即模式，见第 02 课）；
- **GLFW** 负责操作系统窗口与输入事件；
- **OpenGL 3** 负责实际渲染。

mkui 在这三者之上做了三件事：窗口生命周期管理（`Mk::window`）、
多窗口引擎循环（`Mk::mkui`）、模板控件体系（`Mk::wg2`：无继承的模板 struct 控件，
第 03 课起讲授）。框架把 ImGui 的声明、宏和数据布局全部关在
`imgui_mk/src/` 的实现单元里，公开接口只出现框架类型。

## §0.2 环境要求

| 依赖 | 要求 | 说明 |
|---|---|---|
| CMake | 4.5+ | 消费方要 4.5+；C++23 模块文件集、`import std` 和模块元数据导出都依赖它 |
| 生成器 | Ninja | `import std` 目前只支持 Ninja 生成器；VS 里打开 CMake 工程也请选 Ninja 预设 |
| 编译器 | MSVC 19.52+（/std:c++latest） | 实践上仅支持 MSVC；消费方须与产出方同一工具集 |
| 包 | `find_package(mkui)` | 目标 `Mk::mkui`；glfw3 / Assimp 由 `mkuiConfig.cmake` 自动 `find_dependency` |
| 字体 | 系统微软雅黑/黑体/宋体 | 中文显示（库自动回退加载，缺字体时英文不受影响） |

教程是**独立工程**：它的 `CMakeLists.txt` 通过 `find_package(mkui REQUIRED)`
使用已安装的 mkui 包，再把每课的业务模块编成一个可执行目标。配置方式二选一：

```bash
# 方式一：预设（推荐）
cmake --preset default

# 方式二：手工配置
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 12
```

换机器或换安装目录时用 `-DMKUI_ROOT=...` / `-DGLFW3_ROOT=...` / `-DASSIMP_ROOT=...` 覆盖。
mkui 包是单一 Release 配置安装的，教程也默认 Release，避免 CRT 混用。

## §0.3 最小窗口程序逐行走读

从模块化重构后，每课拆成两个文件：

```cpp
// tutorials/modules/lesson00.cppm —— 业务模块（模块接口单元）
export module mkui_tutorial.lesson00;

import std;      // 标准库：字符串/容器/算法全部由此取得（不再逐个包含标准头）
import mkui;     // 框架公开接口（主接口重导出全部分区）

using namespace Mk::wg2;

export int run() {
    // ...
    return 0;
}
```

```cpp
// tutorials/src/tutorial00_first_window.cpp —— 普通启动 TU（唯一不需要模块声明的文件）
import std;
import mkui_tutorial.lesson00;

int main() { return run(); }
```

这两个模块导入的分工：`import std;` 取得标准库；`import mkui;` 取得整个框架公开接口
（主接口 `imgui_mk/modules/mkui.cppm` 用 `export import` 组装
`window / layout / controls / style / events / util` 等接口分区）。
旧版的三个入口文件（窗口封装、引擎循环、主窗口便捷组件）现在都落在
`imgui_mk/modules/window.cppm`（`mkui:window`）一个接口分区里：
`Mk::window` 是窗口封装，`Mk::mkui<WindowT>` 是引擎循环，`Mk::MainWindow` 是可选的糖。

业务代码接着写：

```cpp
Mk::MainWindow<> mainWindow("我的第一个 mkui 窗口", 1280, 800);
```

这行做了远比看上去多的事（§0.4 详述）：创建 GLFW 窗口、创建独立的渲染上下文、
加载中文字体、应用默认主题，并且**自动注册进全局引擎**。

模板参数留空 `<>` 表示默认窗口类型 `Mk::window`。

```cpp
// 界面 = wg2 静态树：结构写一次，值由控件自己每帧拉取
VBox<Id("root"),
    Label<Id("title")>,
    LabelText<Id("frames")>>
    root;
root.at<Id("title")>().text = "你好，mkui —— 这是框架画出来的界面";
root.at<Id("frames")>().name = "运行帧数";
root.at<Id("frames")>().valueFn = [&] {
    return std::to_string(mainWindow.frameIndex());   // 帧序号由引擎提供
};

// 视图直挂：窗口每帧自动布局整棵树（Qt setCentralWidget 语义）
mainWindow.setCentralWidget(root);

Mk::mkui<Mk::window>::run();   // 引擎循环：直到所有窗口关闭才返回
```

`run()` 内部是一个简单循环（伪代码）：

```text
while (注册表里还有窗口) {
    PollEvents();                   // 处理操作系统输入事件
    for (每个窗口) {
        窗口收到关闭请求 ? 真正销毁并移出注册表 : 渲染一帧
    }
    // 按帧率上限等待（事件驱动时空闲窗口不产生新帧）
}
```

所有窗口都关闭后 `run()` 返回，`main` 结束。这就是 mkui 程序的骨架。

## §0.4 构造即注册：引擎与窗口的协作

`Mk::window` 的构造函数最后一步把窗口状态注册进引擎（源码见实现单元
`imgui_mk/src/window_impl.cpp`）：

```cpp
Mk::mkui<window>::RegistrationWindow().Registration(m_Impl);
```

含义拆解：

- `mkui<window>::RegistrationWindow()` 返回**按窗口类型区分的单例引擎**。
  同类型窗口共用一个引擎；不同类型（将来你自定义的窗口类）各有一份注册表。
- `Registration(shared_ptr)` 把窗口的内部状态（`Impl`）**共享**给引擎——
  注意是共享不是转移：你手里的 `mainWindow` 在 `run()` 期间、甚至 `run()`
  返回之后都仍然可用（能查 `valid()` / `nativeWindowHandle()` 判断窗口是否还活着）。

因此你**不需要**手动把窗口交给谁，构造完成的那一刻起引擎已经认识它。
这也是为什么教程程序里 `mainWindow` 是普通局部变量而不是 `new` 出来的。

## §0.5 程序里那两行动态文本

配套程序在窗口里显示了两行"活"的信息：

```cpp
root.at<Id("frames")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };
// 每帧布局时调用一次 valueFn → 帧号一直在涨，界面上的数字就一直在跳
```

它们在提醒你一件第 02 课要展开的事：`LabelText::valueFn` **每帧都从头执行**，
所以帧号会持续增长。如果你显示的是静止的"Hello World"，反而无法区分
"跑起来了"和"卡死了"。

## §0.6 常见错误

1. **构建报标准库模块找不到 / `import std` 无法解析**：生成器不是 Ninja，
   或 CMake 低于 4.5、或没有开启 `CXX_SCAN_FOR_MODULES`。检查
   `cmake --preset default` 与 `CMAKE_GENERATOR=Ninja`。
2. **构建报 `cl.exe` 找不到**：当前 shell 没有 MSVC 环境。用 VS 开发者命令行，
   或先用 `VsDevCmd.bat -arch=amd64` 包装。
3. **窗口一闪而过**：`run()` 前没有任何存活窗口（比如窗口对象在临时
   作用域里构造后立刻析构，且你没有持有 shared_ptr）——注册表为空，
   `run()` 立即返回。教程程序中 `mainWindow` 活到 `main` 结束，不会发生。
4. **中文显示成问号**：老版本库的问题，现由构造函数自动加载系统字体；
   若你在精简版 Windows 上运行需确认 `C:\Windows\Fonts\msyh.ttc` 存在。

## §0.7 练习

1. 把窗口标题改成自己的名字，重新构建运行（验证你的工具链顺手）。
2. 在 `root` 里再加一个 `LabelText`，用 `valueFn` 显示你自己定义的变量。
3. 观察：把帧号的来源换成你自己的计数器（每帧回调里 `++frames`），显示会怎样？
   如果只写 `frames + 1`（不自增）呢？为什么？（答案在第 02 课 §2.2。）

## §0.8 进一步阅读

- `imgui_mk/src/window_impl.cpp` 的 `window` 构造函数与
  `imgui_mk/modules/window.cppm` 的 `MainWindow`：看"构造即注册"与
  `setCentralWidget` 的实现。
- `imgui_mk/modules/mkui.cppm`：主接口只有十几行，`export import` 全部分区，值得通读。
- `imgui_mk/modules/layout.cppm` 中 `layout(root, host)` 的实现：
  理解了它，就理解了"窗口每帧自动布局"到底做了什么。
- 下一课：窗口的生与死——为什么"关闭"在 mkui 里是个需要认真对待的话题。
