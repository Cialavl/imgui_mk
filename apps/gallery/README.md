# MKUI Widget Gallery

Gallery 用 30 个页面演示 wg2 的布局、控件和窗口协作。主窗口左侧是分组导航，右侧显示当前示例和可复制的代码。检查器是独立的原生子窗口，关闭后再次显示会保留音量、静音和标志位。

## 构建和运行

在仓库根目录的 MSVC 开发环境中，按[构建说明](../../README.md#构建)配置 Ninja 构建目录。下面以 SDL3 + Vulkan 为例。

```powershell
cmake --build build/msvc-vulkan-release --target gallery
.\build\msvc-vulkan-release\apps\gallery\gallery.exe
```

- 用 **PageUp** 和 **PageDown** 循环翻页。`GALLERY_START_PAGE` 接受从零开始的整数页码，超出范围的页码会被限制在首尾页，格式错误时使用默认页。
- 通过 **Theme** 菜单切换深浅主题。在第 26 页还能调整强调色和字号。主窗口和检查器同步应用这些设置。
- 通过 **Window → Show/Hide Inspector** 或第 27 页的按钮切换检查器显隐。退出主窗口会同时释放检查器。
- 通过 **Ctrl+O**、**File → Open...** 或第 28 页打开文件选择器。文件页展示路径、字节数及文件开头 1 KiB 是否含零字节。文件内容只读。

## 页面索引

| 页码 | 导航分组 | 实现 |
|---|---|---|
| 0–5 | 布局，含停靠 | [layout.cppm](pages/layout.cppm) |
| 6–11 | wg 体系 | [foundation.cppm](pages/foundation.cppm) |
| 12–18 | 原子控件，其中 14–17 为输入 | [atoms.cppm](pages/atoms.cppm) |
| 19–22 | 容器控件 | [containers.cppm](pages/containers.cppm) |
| 23–24 | 弹窗与颜色 | [containers.cppm](pages/containers.cppm) |
| 25 | 装饰件 | [containers.cppm](pages/containers.cppm) |
| 26–29 | 应用 | [application.cppm](pages/application.cppm) |

## 代码入口

模块 `mkui_gallery` 只导出 `gallery::run(bool smoke = false)`。[main.cpp](src/main.cpp) 解析 `--smoke`，[gallery_run.cpp](src/gallery_run.cpp) 设置字形和主题，再借助 `Mk::engine()` 创建主窗口和检查器。

| 位置 | 职责 |
|---|---|
| [gallery_screen.cppm](modules/gallery_screen.cppm) | `GalleryScreen` 保存 `GalleryUI::View window`。主窗口持有菜单和内容区。`bindGallery` 连接主题、字号和检查器事件。 |
| [gallery_inspector.cppm](modules/gallery_inspector.cppm) | `InspectorScreen` 持有设置与表单。`onCloseRequest()` 返回 `Mk::CloseAction::Hide`。 |
| [gallery_app.cppm](modules/gallery_app.cppm) | 菜单、关于弹窗、页标题和帧统计。 |
| [gallery_actions.cppm](modules/gallery_actions.cppm) | 文件、字号与检查器事件。跨窗口查询帧号时用 `WindowId` 取回有效窗口。 |
| [gallery_pages.cppm](modules/gallery_pages.cppm) | `Catalog` 定义分组和顺序。`PageBook` 自动装配页面，`ContentArea` 处理起始页和翻页快捷键。 |
| [gallery_content.cppm](modules/gallery_content.cppm) | `PageFrame` 组织标题、演示区和代码区，每页单独保留滚动位置。 |
| [gallery_snippets.cppm](modules/gallery_snippets.cppm) | 各页展示及复制的代码片段。 |
| [gallery_glyphs.cppm](modules/gallery_glyphs.cppm) | 中文字形预加载范围。 |

## 新增页面

1. 参照 [PageButton](pages/atoms.cppm) 在对应分区声明页面结构体。用 `title`、`desc` 和 `code` 提供页头与代码，页面自己持有数据和 `root`。需要新片段时在 `gallery::snips` 中定义。
2. 用 `auto pageLayout()` 描述布局，在页面中声明 `decltype(Mk::ui::part(pageLayout())) root{pageLayout()};`。该子树随目录一起挂载。用 `configure(Mk::window&)` 绑定资源和回调，通过 `root["name"_id]` 访问控件。
3. 在 `Catalog` 的相应 `PageGroup` 中插入 `Demo<PageXxx>`。`FramedPage` 在挂载时绑定页头，`PageBook` 维护目录和选择映射。

## 定向验证

```powershell
$env:GALLERY_START_PAGE = '14'
.\build\msvc-vulkan-release\apps\gallery\gallery.exe --smoke
```

`--smoke` 打开两个原生窗口，从指定页开始遍历，检查绘制回调、可用区域、导航选中项、页标题和首尾循环。随后通过菜单回调切换主题，检查检查器隐藏、恢复、状态保留和随主窗口退出。验证通过时返回 0，运行期间不会操作系统文件选择器或剪贴板。

Windows 下发生未处理异常时，诊断信息尝试写入 `%TEMP%\mkui_gallery_crash.txt`，包含异常码、地址、主窗口帧号和调用栈地址。
