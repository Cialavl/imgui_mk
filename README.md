# imgui_mk

C++23 GUI 库：封装 ImGui + GLFW + OpenGL，Windows 优先。唯一的控件体系是
`Mk::wg`——无继承的模板 struct 控件（组合壳 `Control<Self, Style, Ts...>`
+ 类型擦除 Node 树 + 两遍布局）。

## 组件

| 目录 | 说明 |
|---|---|
| `imgui_mk/` | 库（头部为主）：`window.h/mkui.h/Mainwindow.h` + `ui/`（wg 体系四头：wg.h / wg_controls.h / wg_style.h / wg_file.h）+ `string_mk/` |
| `apps/gallery/` | 控件画廊（wg 全量展示，双窗口 + 文件对话框 + 主题） |
| `test/` | GUI 示例（test/test2/test3 + test16..20 wg 验证）+ gtest 单元测试 |
| `tutorials/` | 教学课程（13 课 + 2 附录），独立 CMake 工程，经 `find_package(mkui)` 使用已安装的包 |

## 构建

默认 **/MT 静态运行库**（Debug 为 /MTd），GLFW 3.5.1 作为**源码依赖**直接加入构建
（默认 `C:\Cpp_Libs\src\glfw-3.5.1`）：

```bash
cmake -S . -B out/build/x64-Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
# 需 MSVC 环境：VsDevCmd.bat -arch=amd64 包装
cmake --build out/build/x64-Debug --target gallery unit_tests test16
ctest --test-dir out/build/x64-Debug/test --output-on-failure
```

构建选项：
- `-DMKUI_STATIC_RUNTIME=OFF`：改用动态 CRT（/MD、/MDd）
- `-DMKUI_GLFW_SOURCE_DIR=...`：指定 GLFW 源码目录；目录不存在时回退 `find_package(glfw3)`
- `-DMKUI_GLFW_FROM_SOURCE=OFF`：强制使用已安装的 glfw3

依赖：CMake 4.1.1+、MSVC（C++23）、Assimp（`C:\Program Files (x86)\Assimp`）；
GLFW 默认由源码编译（静态）。`imgui/`、`glad/` 树内 vendored。

### 安装静态库包

```bash
cmake --install out/build/x64-Release --prefix C:/Cpp_Libs/mt/Release/mkui
```

输出 `include/` + `lib/{imgui_mk,imgui,glad}.lib` + `lib/cmake/mkui/` + `docs/`；
消费方 `set(CMAKE_PREFIX_PATH "C:/Cpp_Libs/mt/Release/mkui")` 后 `find_package(mkui REQUIRED)`，
目标 `Mk::mkui`（/MT 静态运行库，glfw3 由消费方环境提供）。

文档随包安装到 `<prefix>/docs/`：

```
docs/README.md             lib.README（本文件）
docs/tutorials/            教学课程（README + lessons/*.md，13 课 + 2 附录）
docs/test/README.md        测试体系说明
docs/wg2/README.md         wg2 控件层说明
docs/gallery/README.md     画廊应用说明（apps/ 就位时）
```

只要库、不要文档：`-DMKUI_INSTALL_DOCS=OFF`；也可单独装/更新文档
`cmake --install <build-dir> --component docs --prefix <prefix>`。
