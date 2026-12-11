# mkui Widget Gallery

wg2 控件库的演示外壳：一个主窗口 + 一个检查器子窗口，30 个演示页按分组挂在左侧导航。

## 目录职责

应用是 C++23 模块 `mkui_gallery`：`src/main.cpp` 是唯一普通启动 TU（`import mkui_gallery;` →
`gallery::run()`），界面代码按目录拆成接口分区。

| 文件 | 职责 |
|---|---|
| `src/main.cpp` | 程序入口（普通 TU）：只是 `import std; import mkui_gallery;` + `return gallery::run();` |
| `src/gallery_run.cpp` | `gallery::run()`：设全局主题、字形登记、崩溃自诊断、构造 gallery 主窗口并跑主循环（模块实现单元，需要时在全局模块片段包含 windows.h） |
| `modules/gallery_app.cppm` | 分区 `:app`：菜单栏 / 状态栏 / 检查器子窗口 / 菜单事件（ToggleInspector、OpenFile）/ 界面用字表（不依赖内容区） |
| `modules/gallery_content.cppm` | 分区 `:content`：内容区组件 + 页面骨架 + 组合界面 `GalleryWindow : Mk::MainWindow` / `GalleryLayout`（依赖内容区，故不放 `:app`，避免分区 import 环） |
| `modules/gallery_pages.cppm` | 分区 `:pages`：30 个演示页 |
| `modules/gallery_snippets.cppm` | 分区 `:snippets`：每页 `Code` 区展示的示例代码字符串 |
| 迁移前旧文件 | `src/content_area/`、`src/data/`、`src/tools/` 等 45 个 `.h` 全部删除；`src/` 下只剩 `main.cpp` 与 `gallery_run.cpp` |

### 内容区与页面（模块分区）

| 模块分区 | 职责 |
|---|---|
| `modules/gallery_content.cppm`（`:content`） | 界面：`ContentArea` 组件——持有框架页簿（`HBox<NavTree, PageHost>`）与 30 页数据；`setup(ctx)` 注册翻页快捷键、`ready(ctx)` 注入注册 + 页标题服务 + 启动页；页面骨架（`SectionHead` / `PageDemo` / `CodeBlock` / `DemoPage`）+ 分组常量 + 30 页注册表 |
| `modules/gallery_pages.cppm`（`:pages`） | 演示页内容：一页一个结构体，子目录 = 侧栏分组 |
| `modules/gallery_snippets.cppm`（`:snippets`） | 每页 `Code` 区展示的示例代码字符串 |

## 页面契约

每个页面是一个自包含的结构体，**自己持有演示数据**：

```cpp
struct PageText {
    static constexpr const char* title = "文本显示";
    static constexpr const char* desc  = "..一句话说明..";
    static constexpr std::string_view code = snips::kTexts;

    using Root = Mk::wg2::VBox<Mk::wg2::Id("root"), /* ... */>;
    Root root;

    PageText() { root.at<...>().text = "..."; }   // 初始化自己的控件树
};
```

约定：

- **数据归页面**：不在页面之间共享状态；需要别的组件的数据就拿到显式引用或订阅事件。
- **构造参数是引用或指针时**，必须存成成员再用 `[this]` 捕获——`[&]` 捕获形参会悬垂（历史上两次崩溃都源于此）。
- 页面不自绘外壳：标题/描述/代码由 `DemoPage<Content>` 统一装配（`setup()`），演示槽由 `renderTo()` 渲染。

## 加一个页面

1. 在 `modules/gallery_pages.cppm` 加一个页面 struct（按上面的契约；注释里的分组顺序即侧栏顺序）；
2. 在 `modules/gallery_content.cppm` 的 `DemoPages` 加一个 `DemoPage<PageXxx>` 成员；
3. 在同文件 `registerAll()` 里 `add(pageXxx, kGroupXxx)`——声明顺序即侧栏顺序；
4. 需要示例代码就在 `modules/gallery_snippets.cppm` 的 `gallery::snips` 里加一段 `std::string_view`。

## 组件间通信

引擎提供类型化事件通道（`on<E>` / `emit<E>`），gallery 用它做三件事：

| 事件 | 发送方 | 接收方 |
|---|---|---|
| `ThemeChanged` | 主题菜单 / 主题页 | 各窗口（自己 `setTheme`） |
| `ToggleInspector` | Window 菜单 / 多窗口页 | 检查器窗口（自己 show/hide） |
| `OpenFile` | File 菜单 / Ctrl+O | 文件页（自持 FileDialog） |

## 调试

- `GALLERY_START_PAGE=<0..29>`：启动即打开指定页，便于按页复现；
- 崩溃自诊断写入 `%TEMP%\gallery_crash.txt`（字段：异常码、地址、窗口帧号）。