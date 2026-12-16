# MKUI 验收记录

2026-12-15 在 Windows x64 上使用 MSVC 19.52、CMake 4.5.1、Ninja、C++23 和 Release 静态运行库。窗口采用 SDL3，呈现采用 Vulkan 异步渲染。框架在独立目录全量重建，正式 SDK 安装到 `C:/Cpp_Libs/mt/lib/Release/mkui`。对应的[设计与约定](mkui-design.md)和[验收条件](mkui-design.md#acceptance)分别说明接口和适用范围。

## 构建与运行

| 对象 | 实测结果 | 检查方法 |
|---|---|---|
| 框架 | 全量构建成功 | 库、Gallery、两种工作台、其他示例、测试与基准程序完成编译链接 |
| 独立 SDK 消费 | 7 个示例、15 个教程目标、48 个学习程序构建成功 | 各工程通过 `find_package(mkui)` 使用本地安装包 |
| 类型约束 | 1 个正确用法编译通过，11 个错误用法被编译器拒绝 | 缺失路径、越级路径、错误控件接口、重复 ID、歧义后代、临时资源、裸指针、字段类型错误、参数类型错误、重复连接和已删除的窗口入口 |
| 双计数器 | 最终值为 −1 和 0 | 两个同类型窗口相互独立 |
| 音频工作台 | 35 帧，结果 100，未命中数 0 | 子窗口隐藏恢复、切换承载、投递进度和独立监视器 |
| Gallery | 30 页全部通过，42 帧 | 导航、绘制、主题、检查器显隐及退出 |
| 纯 UI 任务工作台 | 4 帧，退出后视图失效 | 三个不同局部根、各自标题和未连接的按钮 |
| 业务任务工作台 | 4 帧，退出后视图失效 | 依次触发开始，检查 40%、20%、80% 三个模拟进度，再暂停推理、重置下载，训练保持原状态 |

[工作台验证程序](../test/workbench_smoke.cpp)分别导入纯 UI 和业务版模块，直接调用控件的点击动作。它验证回调与作业状态的对应关系。示例中的训练、推理和下载只更新内存中的模拟作业。

## 定向测试

11 个测试组共 188 项通过。选中的用例包括原生窗口，测试组外的场景未计入结果。

| 测试组 | 数量 | 重点 |
|---|---:|---|
| `Wg2Builder` | 6 | 片段、静态结构、资源推导、多资源及装饰容器 |
| `Wg2Core` | 28 | 静态树、动态节点身份和访问 |
| `Wg2Properties` | 7 | 受控写入、缓存与换绑 |
| `Wg2Layout` | 44 | 布局范围、测量、裁剪与停靠 |
| `Wg2Nav` | 19 | 页簿、分组与选择状态 |
| `Wg2Comm` | 30 | 注册、消息与事件 |
| `Wg2Loop` | 8 | 调度与关闭 |
| `Wg2Post`、`Wg2PostCapacity` | 13 | 队列批次、容量和生命周期 |
| `Wg2PostNative` | 31 | 真实窗口、组件激活顺序、清理、关闭决策和失效引用 |
| `Wg2Acceptance` | 2 | 反复切换后释放资源，主题及字体覆盖跨宿主保持 |

在已构建的 `build/release` 目录中可以复现上述定向检查。

~~~powershell
.\test\unit_tests.exe --gtest_filter=Wg2Builder.*:Wg2Core.*:Wg2Properties.*:Wg2Layout.*:Wg2Nav.*:Wg2Comm.*:Wg2Loop.*:Wg2Post.*:Wg2PostCapacity.*:Wg2PostNative.*:Wg2Acceptance.RepeatedRebind*:Wg2Acceptance.MainWindowAppearance*
.\mkui_chain_counter.exe --smoke
.\mkui_workspace.exe --smoke
.\apps\gallery\gallery.exe --smoke
.\check_workbench_pure.exe
.\check_workbench_connected.exe
~~~

## 范围边界

学习程序逐一检查原生窗口出现和正常关闭。交互逻辑由上述定向用例和工作台程序覆盖。此次未对每课的所有操作逐项做人工验收，未运行系统文件对话框、混合 DPI 设备实验、GPU 故障注入或性能基准。性能采样入口见[测试说明](../test/README.md)。
