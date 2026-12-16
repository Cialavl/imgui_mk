# MKUI 测试与性能采样

构建入口为 [test/CMakeLists.txt](CMakeLists.txt)。`unit_tests` 包含 GoogleTest 用例和编译期约束。`mkui_smoke` 运行离线帧，`wg2_bench` 用于单独采样。[验收范围](../docs/mkui-acceptance.md)列出已有记录及其限制。

| 入口 | 执行环境 | 覆盖范围 |
|---|---|---|
| CTest 的 `unit_tests` 标签 | 离线 | 控件、布局、事件、调度和资源 |
| `Wg2PostNative`、`Wg2Acceptance` | SDL3 原生窗口、支持呈现栅栏的 Vulkan 设备 | 窗口生命周期、异步渲染和故障回收 |
| `Wg2Desktop` | 交互桌面及对应设备 | 文件对话框、混合 DPI、拼音输入 |
| Gallery、双计数器、工作台的 `--smoke` | 原生窗口 | 应用层交互与关闭 |
| `check_workbench_pure`、`check_workbench_connected` | 原生窗口 | 面板独立性、开始、暂停、重置和解绑 |
| `wg2_bench` | 由场景决定 | 帧间隔、队列、资源和可见区开销 |

[公共夹具](modules/mkui_test_support.cppm)提供离线 ImGui 上下文、位置探针、模拟窗口和输入注入。每份用例源码都是 `mkui_tests` 的模块实现单元，直接编入 `unit_tests`，由 GoogleTest 静态登记。

## Builder 和多窗口定向验收

- [wg2_builder_test.cpp](wg2_builder_test.cpp) 在编译期检查创建窗口的返回类型、帧回调、布局描述的封装和视图下标的引用类型。`Wg2Builder.*` 覆盖初值、资源换绑和局部失效。
- `Wg2PostNative.TypedViewTracksOnlyItsOwnContent` 检查同类型窗口隔离、原位替换、槽复用和失效视图。`TypedPageBookAndResourceViews` 覆盖资源只读性及自动装配。`FactoryComponentsConstructInPlaceAndRetireAfterTraversal` 检查不可移动组件的原位构造，以及遍历中移除后的弱引用和析构时机。
- [wg2_window_post_test.cpp](wg2_window_post_test.cpp) 通过假时钟和假窗口检查每窗口限帧、批次顺序与等待。[wg2_window_post_native_test.cpp](wg2_window_post_native_test.cpp) 使用真实窗口验证投递和取消。
- `Wg2PostNative.AutomaticPageAssemblyAndCleanupWithoutHooks` 覆盖不写就绪和清理钩子的嵌套页簿，`Wg2PostNative.TreeTraversalAndWindowBusIsolation` 覆盖父子关系、窗口间的事件隔离和关闭后的订阅失效。
- 在对应构建目录下，`mkui_chain_counter.exe --smoke` 和 `mkui_workspace.exe --smoke` 分别运行双计数器和多窗口场景。两个计数器交替操作后关闭其中一个，继续验证另一个。工作台切换尺寸、VSync、纹理和字体，关闭再打开训练窗，检查波形重建、最终进度、完成日志、独立监视器及过期发送端。真实中文输入与跨屏 DPI 另按[引擎验收计划](../docs/mkui-design.md#acceptance)操作。

### 页面、订阅与回收回归

- `Wg2Nav.*` 检查嵌套目录删除、页面自删、选页回写、批量回调状态、装配中断以及外框重复挂载与解绑。
- `Wg2Comm.Event*` 检查派发期间退订、清空、追加和嵌套派发。`Wg2Post.AllBatchesFreezeBeforeCrossWindowCallbacks` 用假时钟验证跨窗口的批次边界。
- `Wg2PostNative.FrameMountFailureRetiresWithoutPublishingOrReusingSlot` 在真实窗口绘制期间触发子窗口挂载失败，检查上下文、业务析构、查询与槽位。`Wg2PostNative.VisibilityPostsWaitUntilAfterFirstFrame` 检查显示通知、已排队任务、首帧和下一批任务的先后关系。

### 遍历、排列与列表回归

- `Wg2Comm.Runtime*` 和 `Wg2Layout.Window*` 覆盖遍历时删除、同帧移除再挂回、槽位失效和布局复用。`arranged` 统计重新求解的矩形，`reused` 统计复用的矩形，两者都要提交可见项交互。
- `Wg2P0.VirtualList*`、`Wg2P1.NativeMultiSelect*` 和 `Wg2P1.SelectionModel*` 覆盖行高变化、筛选后滚动位置、稀疏键范围选择、绘制回调中的换绑和滚动请求。
- `Wg2PostNative.ShortcutUpdatesModelBeforeDrawingSameFrame` 和 `Wg2PostNative.InactiveTabDoesNotReportTransientShow` 需要前台原生窗口，检查快捷键生效时机与后台页签显隐通知。

### 停靠与工作区回归

- `Wg2P3.*` 用离线夹具回放页签拖动，检查合并、排序、拆分、越界浮动和绘制时增删。另检查同名页签按业务键恢复及删除兄弟后的活动页和控件 ID，以及删除后再添加时旧编号失效。
- `Wg2PostNative.Workspace*` 和 `Wg2PostNative.ActiveModal*` 检查恢复时的模态限制、嵌套可见性和错误回滚。
- `Wg2Acceptance.TabDrag*` 在 SDL 原生宿主注入鼠标事件，检查拖出、停回、逻辑窗口及发送端。`Wg2Acceptance.FloatingCenters*` 将父窗部分移出工作区，检查子窗居中和窄窗可达性。两项都不能代替双屏混合 DPI 实测。

## 桌面专项验收

以下场景依赖原生桌面。两种任务面板可分别运行 `check_workbench_pure` 与 `check_workbench_connected`，检查局部根、按钮分派和解绑。

- [原生专项](wg2_native_acceptance_test.cpp)用 `unit_tests --gtest_filter=Wg2Acceptance.*` 运行。分派表局限于当前测试创建的设备。取图前模拟忙、超时、过期、表面和设备丢失。次优与呈现丢失保留真实同步操作，提交失败单独检查取图信号量的回收。
- `SlowSwapchainLeavesHostResponsiveAndCanBeCancelled` 暂停浮窗首次建链，在此期间让主窗从 480 改宽至 520 像素，检查主窗完成重建、至少三次新呈现和一次投递后再撤销切换。`IncompleteSwapchainsNeverPublishAndWorkspaceCanRetry` 注入零尺寸和空呈现模式。`HiddenFramesAreDiscardedAcrossAcquireAndSubmit` 分别在真实取图和真实提交后隐藏、恢复窗口，检查旧代未送显且新代正常呈现。
- 需要同步验证时，仅在测试进程中设置 `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` 和 `VK_LAYER_VALIDATE_SYNC=1`。检查标准输出和标准错误中的验证消息，不能只依据退出码判定。
- `Wg2Desktop.FileDialogMultiplePathsAndCancel` 需要交互桌面和进程选项 `MKUI_DESKTOP_DIALOG=1`。该项会操作系统文件选择器，独立于 Gallery 的页面遍历。
- `Wg2Desktop.MixedDpiMonitors` 寻找两块缩放不同的活动屏幕并将原生窗口移过去再移回。缺少第二块屏幕会明确跳过。受控比例切换不计入这项实测。
- `Wg2Desktop.PinyinComposition` 须在测试进程设置 `MKUI_DESKTOP_IME=1` 并按名称运行。使用微软拼音，向前台测试输入框发送拼音按键，分别检查内嵌和独立窗口的预编辑、系统候选定位和单次提交。测试期间应保持测试窗口前台焦点。
- 从仓库根目录调用 `ctest --test-dir <构建目录> -R "^Wg2Loop$"` 可单独运行调度用例。默认 CTest 只登记离线测试。配置时指定 `-DMKUI_REGISTER_NATIVE_TESTS=ON` 可追加 `Wg2PostNative`，包含原生窗口与故障注入测试。文件对话框、物理跨屏和实机拼音需按用例名单独指定。

## 性能采样

[性能程序](bench_acceptance.cpp)运行方式为 `wg2_bench 场景 [预热秒数 采样秒数 轮数]`，默认每轮预热 10 秒、采集 60 秒，连续三轮。无参数保留文本微基准。每轮独立计算最近秩分位数，`round=0` 为预热，不计入结果。

| 场景 | 观测内容 |
|---|---|
| `offline` | 固定 128 节点的宽树和深树、窗口直接项测量和排列、百万行索引定位和可见行数 |
| `idle` | 每轮按等时段切换可见、隐藏及两种后台投递状态。剔除显隐过渡后记录等待次数、帧数、单核 CPU 百分比和投递延迟 |
| `workspace` | 每轮依次测量进度、文本、缩放、内嵌波形、浮动波形、循环切换。记录主窗口帧间隔和控件更新计数 |
| `switch` | 单独重复浮动、停回和主窗改尺寸。`wg2_bench switch 2 32 1` 预热 2 秒后集中采集 32 秒 |

将 `MKUI_FRAME_STATS=1` 限于原生采样进程，保留两个输出流。按 `start`、`end` 和 `at` 的单调时钟秒值关联阶段与呈现。`dispatch` 从事件时间戳到 UI 派发，`input` 到呈现调用返回，均为毫秒。帧日志还记录快照字节、替换计数、在途帧槽和待回收交换链。性能采样与 GPU 验证分开运行。

工作台会在标准输出标记超过 25 ms 的主窗帧间隔 `gap` 和起止时刻。`window-events` 汇总这段时间内基准进程的移动、改尺寸、重绘、焦点和显隐事件，便于复查环境变化。标准错误中的 `[bench] wait` 表示单次等待超出请求 4 ms 以上。这两个数仅用于筛选日志。`host create` 记录 SDL 建窗时间，`target init` 记录 Vulkan 绘制资源初始化，`swapchain ... create` 记录驱动创建交换链所用时间，`float show` 记录显示窗口所用时间。这些操作的 `at` 均为开始时刻，帧日志的 `at` 为呈现调用返回时刻。后台准备与原窗口呈现可重叠，不能将各段时间直接相加作为停顿。

启用帧统计时，后台线程写出最多 512 条待写记录。输出流阻塞超过 4 ms 时记录 `write-log`。退出时如有 `dropped-logs`，这次采样的相邻日志可能跨越多帧，不能用它计算最长呈现间隔。按事件时间戳分析，跨线程的文本顺序不保证时间先后。

- `dock hide`、`destroy-window`、`apply-size` 和 `pump` 分别对应隐藏、销毁原生窗口、应用布局和事件处理。后者只记录超过 4 ms 的调用。
- `rebuild` 包含回收检查、能力查询、建链和配置视图。交换链记录里的 `query`、`create`、`views` 分列这几段。`destroy-target` 是空闲目标的销毁耗时。
- 帧记录中的 `queue` 包含等待重建的时间。`acquire` 自首次取走快照计至取图成功，超过 4 ms 时另列 `before-acquire` 和 `driver-acquire`。`pending` 区分提交回执、呈现回执和图像暂不可用。`sleep` 和 `delay` 是调度线程的计划和实际等待时间，超出 3 ms 才打印。
- `Wg2Acceptance.SlowRebuildKeepsPeerPresentingAndUsesLatestExtent` 在主窗重建时暂停创建交换链，检查另一窗口继续呈现、消息派发和再次改尺寸后的恢复。

`textures` 统计变更版本的完整像素大小，`upload` 为实际上传字节，`patch=1` 表示复用旧图像并传输脏矩形。`retry` 标记未完成的呈现尝试，`epoch` 与 `live` 不同表示该快照已失效。`collect` 仅记录超过 4 ms 的空闲回收。工作台基准需要主窗持续可见，进入空闲等待时发现主窗已隐藏或最小化会终止采样。测试隐藏窗口请用 `idle`。

## 按改动选择用例

CTest 以测试套件为单位登记离线用例，统一标记 `unit_tests`，不再重复登记同名聚合用例。原生集成组须显式启用。过滤器没有匹配项时，CTest 会把该组记为失败。查询具体名称可在相应构建目录运行 `test/unit_tests.exe --gtest_list_tests`。

| 变更范围 | 建议筛选 | 验证内容 |
|---|---|---|
| 类型与挂载 | `Wg2Core.*`、`Wg2Properties.*`、`Wg2Builder.*` | 编译期路径、受控属性、资源绑定、挂载与几何缓存 |
| 控件 | `Wg2Component.*` | 输入、文本、颜色、装饰器、菜单、弹窗、页签、表格与交互状态 |
| 组合布局 | `Wg2Layout.*` | 盒布局、网格、换行、叠放、子窗口、尺寸约束和窗口排列 |
| 动态子项 | `Wg2Comm.Runtime*`、`Wg2Comm.AnyWidget*` | 条件显隐、遍历期间增删、槽位身份和生命周期 |
| 页面与导航 | `Wg2Nav.*` | 分组展开、索引和页号、页面资源清理与装配失败 |
| 窗口与调度 | `Wg2Loop.*`、`Wg2Comm.*` | 单一引擎、事件订阅、限帧、挂载和关闭 |
| 后台消息 | `Wg2Post.*`、`Wg2PostCapacity.*` | 入队顺序、唤醒、容量、异常和取消 |
| 大列表和选择 | `Wg2P0.*`、`Wg2P1.*` | 可变行高、锚点、数据排序、业务键、筛选和多选 |
| 主题、停靠、组件封装 | `Wg2P2.*`、`Wg2P3.*`、`Wg2P4.*`、`Wg2P5.*` | 密度、停靠树、叠放组件、样式覆盖和恢复 |
| 字符串 | `MkString.*`、`MkStringDeathTest.*` | 构造、拷贝、赋值、容量边界和错误路径 |
| 原生窗口 | `Wg2PostNative.*`、`Wg2Acceptance.*` | SDL3/Vulkan 宿主、异步重建、故障注入、输入、停靠、回收和消息 |
| 桌面专项 | `Wg2Desktop.*` | 系统文件对话框、混合 DPI 和实机拼音，需对应硬件和交互桌面 |

### 布局和数据量回归

- [网格与叠放](wg2_layout_grid_wrap_test.cpp)比较静态与动态网格的自然宽度、换行约束和窄窗口行为。[嵌套布局](wg2_layout_nested_test.cpp)检查分轴内边距、剩余高度和隐藏子项。
- [动态容器](wg2_comm_dynamic_test.cpp)检查移除未画的兄弟项后本轮轨道不变、下次布局压缩空位，以及所有页签隐藏后的首帧恢复。
- [表格](wg2_components_table_test.cpp)对 1 万行倒序数据检查首帧取值次数和显式排序，验证清除排序后恢复原始行序。高度测试覆盖滚动外框、表头、内边距、最小行高及多行文本。
- [导航](wg2_nav_test.cpp)检查嵌套分组、折叠期间追加页面、整树复制和删除页面后的标题映射。

## 运行

按[根项目构建说明](../README.md#构建)启用 `BUILD_TESTING`，指定与静态 CRT 匹配的 `GTest_DIR`。以下命令按用例名选择相关验证。

```powershell
$b = "build/release"
cmake --build $b --target unit_tests
& "$b/test/unit_tests.exe" "--gtest_filter=Wg2Layout.Window*:Wg2Core.DynamicBinding*:Wg2P0.VirtualList*:Wg2P3.*"
& "$b/test/unit_tests.exe" "--gtest_filter=Wg2PostNative.*:Wg2Acceptance.*"
```

原生组会打开 SDL3 窗口，需要 Vulkan 图形和呈现支持。`WorkspaceRestoresByKeyAndRejectsPartialChanges` 主动输入损坏记录，预期输出拒绝原因。离线消息测试会模拟唤醒失败和回调异常，请以 GoogleTest 断言和程序退出码判断结果。

## 验证边界

离线夹具可以验证节点身份、布局几何、属性失效、导航和队列顺序。原生组还检查窗口切换、纹理归属、模态输入、隐藏投递和父子回收。中文输入、文件选择器和混合 DPI 的实机检查见桌面专项。显示器拔插另行验证。完整矩阵见[设计文档](../docs/mkui-design.md#acceptance)。
