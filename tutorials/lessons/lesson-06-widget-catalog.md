# 第 06 课：wg2 控件目录

配套程序：`modules/lesson06.cppm` + `src/tutorial06_catalog.cpp`，构建目标 `tutorial06`。
使用 `Mk::ui` 的布局函数声明控件，通过 `window["tabs"_id]["t1"_id]` 逐层访问。
宿主程序只需 `import std;` + `import mkui;`——控件声明全部来自主接口重导出的接口分区。

> 通用约定：公开类型里没有 `ImVec2` / `ImVec4` / `ImU32` / `ImFont*` / `ImTextureID`。
> 对应框架类型是 `Vec2` / `Vec4` / `Color32` / `FontHandle` / `TextureHandle`；
> 标志位常量在 `winflags::` / `tableflags::` / `popupflags::` / `inputtextflags::` 等命名空间里。

## 布局

下列配置片段放在屏幕构造函数内，使用 `CatalogUI::View window` 和 `using namespace Mk::ui;`。数值、布尔值、表头和行数据由屏幕成员保存。

```cpp
namespace CatalogUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).children(
            inputText<64>("txt"_id), inputInt("int"_id),
            sliderF("vol"_id), dragF("drag"_id),
            labelText("lbl"_id), label("text"_id, "文本"), textColored("tc"_id),
            progressBar("bar"_id), plotLines("plot"_id),
            scroll("sub"_id, label("sl"_id, "内容")),
            tabBar("tabs"_id,
                tab("t1"_id, label("tl"_id, "内容一")),
                tab("t2"_id, label("t2l"_id, "内容二"))),
            collapsing("coll"_id, label("cl"_id, "折叠内容")),
            tree("tree"_id, label("leaf"_id, "树叶")),
            popup("pop"_id, label("pl"_id, "弹窗内容")),
            popupModal("modal"_id, label("ml"_id, "模态内容")),
            textTable("tt"_id), fnTable("ft"_id));
    }
    using View = decltype(layout())::View;
}
```

## 输入类

```cpp
auto& txt = window["txt"_id];
txt.name = "文本";
txt.setText("可编辑");

auto& integer = window["int"_id];
integer.name = "整数";
integer.value = &intVal;

auto& vol = window["vol"_id];
vol.name = "滑块";
vol.value = &volValue;             // 可选 vol.mn / vol.mx / vol.format

auto& drag = window["drag"_id];
drag.name = "拖拽";
drag.value = &dragValue;
```

需要动态长度字符串时用 `InputTextString`；多行输入用 `InputTextMultiline<Id, N>`。
输入选项统一走位标志：`inputtextflags::CharsDecimal`、`inputtextflags::AllowTabInput` …

## 显示类

```cpp
auto& lbl = window["lbl"_id];
lbl.name = "状态";
lbl.valueFn = [&] { return std::to_string(frameIndex); };

auto& text = window["text"_id];
text.text = "文本";
text.textColor = ColorSlot::TextLink;   // 可选：主题色槽

auto& tc = window["tc"_id];
tc.text = "彩色";
tc.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);

auto& bar = window["bar"_id];
bar.fraction = &frac;                // 或 bar.fractionFn = [&] { return anim; }
bar.overlay = "进度";

auto& plot = window["plot"_id];
plot.name = "曲线";
plot.values = &history;              // 或 valuesFn 每帧生成
```

## 容器类

```cpp
auto& sub = window["sub"_id];
sub.idname = "sub";
sub.height = 220.0f;
sub.border = true;

auto& tabs = window["tabs"_id];
tabs.idname = "tabs";
tabs["t1"_id].title = "第一页";        // 页标题

auto& coll = window["coll"_id];
coll.title = "折叠面板";
coll.defaultOpen = true;

auto& tree = window["tree"_id];
tree.title = "树节点";
tree.defaultOpen = true;
```

页签内容区的显隐归 `TabBar` 所有（每帧按 `active` 下发）；应用要隐藏整页用
`Tab::open`（关闭钮语义）或把该页从树里去掉，不要自己 `setVisible(Tab)`。

## 弹窗类

```cpp
// modalOpen 是屏幕的 bool 成员。
auto& pop = window["pop"_id];
pop.open = true;          // bool 值：置 true 请求打开，绘制时消费并清回 false
pop.idname = "myPopup";   // 需要与 OpenPopup 的 ID 对应时显式设

auto& modal = window["modal"_id];
modal.idname = "myModal";
modal.windowOpen = &modalOpen;   // 非空：显示原生关闭钮并回写
```

弹窗内子项按流式排布（`drawFlow`），不需要外层再包 `VBox`；
关闭当前弹窗用 `Mk::wg2::closePopup()`（旧 `ImGui::CloseCurrentPopup()` 的框架入口）。

## 表格类

```cpp
// 将以下两项声明为屏幕成员。
const char* const kHeaders[] = {"名称", "数值"};
std::vector<std::vector<std::string>> rows = {{"alpha", "1"}, {"beta", "2"}};

// 构造函数中绑定表格。
auto& tt = window["tt"_id];
tt.headers = kHeaders;         // const char* const*
tt.headerCount = 2;
tt.rows = &rows;               // const std::vector<std::vector<std::string>>*
tt.flags = tableflags::Borders | tableflags::RowBg;

// 函数式单元格
auto& ft = window["ft"_id];
ft.headers = kHeaders;
ft.headerCount = 2;
ft.rowCount = 100;
ft.cell = [](int r, int c) { return "(" + std::to_string(r) + ", " + std::to_string(c) + ")"; };
```

排序/多选/虚拟化见 `DataTable`、`VirtualList`；行内按钮、进度条等复杂行内容用
`Table` 的 `row` 回调直接提交控件树。

## 练习

用 `column` 把输入、显示、容器、弹窗各选一个控件组成页面，并全部用路径访问配置；
再给表格加一列，把 `tableflags::Resizable` 打开，拖动列宽观察 `hint()` 的变化。
