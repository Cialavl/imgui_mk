# 第 11 课：异步文件对话框

配套程序：`modules/lesson11.cppm` + `src/tutorial11_filedialog.cpp`，构建目标 `tutorial11`。
文件对话框（Windows 系统对话框的异步封装）在 `imgui_mk/modules/controls_container.cppm`
（`mkui:controls_container`）里，公开类型是 `Mk::wg2::FileDialog`——已经接进主接口，
`import mkui;` 就能用，不再包含任何 `file.h`。

## 11.1 打开对话框

```cpp
Mk::wg2::FileDialog dlg;   // 对象必须活过整个 run()

dlg.open("选择一个文件", {
    {"文本文件", "*.txt;*.md;*.cpp;*.h"},
    {"所有文件", "*.*"},
});

// 其他入口：
// dlg.save("保存为", "untitled.txt", {{"文本文件", "*.txt"}});
// dlg.pickFolder("选择曲库目录");
```

`open/save/pickFolder` 都是**立即返回**：真正的系统对话框跑在专用 worker 线程
（STA COM），主循环继续逐帧渲染。

## 11.2 每帧轮询

两种等价写法，二选一：

```cpp
// A. 引擎托管：窗口每帧替调用 poll，完成时回调（空串 = 用户取消）
mainWindow.watchFileDialog(dlg, [&](std::string path) {
    lastPath = path.empty() ? "（用户取消了）" : path;
});

// B. 自己每帧 poll（等价，但需要自己保证每帧调用一次）
mainWindow.onFrame([&] {
    std::string path;
    if (!dlg.poll(path)) return;          // 未完成：本帧什么都不做
    if (path.empty()) { /* 用户取消 */ }
    else { /* 打开文件 */ }
});
```

`dlg.busy()` 返回是否仍在工作中（`true` 期间重复 `open()` 是空操作）。

## 11.3 生命周期

- 对话框对象必须与 `run()` 同寿（`watchFileDialog` 内部按引用捕获）；
- worker 线程在主循环不冻结的前提下等待用户选择，完成后由主线程回调；
- 拿到结果路径后主线程再做文件 IO / 解析——不要在 worker 线程碰 UI；
- 取消返回空串；`busy()` 为 `true` 期间界面照常响应，可用 `Spinner` 显示"工作中"。

## 练习

在页面里加选文件按钮和路径显示；再加一个 `Spinner`，用 `dlg.busy()` 驱动它的显隐
（`setVisibleFn(spinner, [&] { return dlg.busy(); })`）。
