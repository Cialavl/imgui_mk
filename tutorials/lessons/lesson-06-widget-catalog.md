# 第 06 课：wg2 控件目录

配套程序：`modules/lesson06.cppm` + `src/tutorial06_catalog.cpp`，构建目标 `tutorial06`。
所有控件都按 `控件<Id("...")>` 形式使用，子控件路径用 `at<Id(...)>()`；
宿主程序只需 `import std;` + `import mkui;`——控件声明全部来自主接口重导出的接口分区。

> 通用约定：公开类型里没有 `ImVec2` / `ImVec4` / `ImU32` / `ImFont*` / `ImTextureID`。
> 对应框架类型是 `Vec2` / `Vec4` / `Color32` / `FontHandle` / `TextureHandle`；
> 标志位常量在 `winflags::` / `tableflags::` / `popupflags::` / `inputtextflags::` 等命名空间里。

## 输入类

```cpp
InputText<Id("txt"), 64> txt;      // 固定容量缓冲（N 编译期）
txt.name = "文本";
txt.setName("可编辑");

InputInt<Id("int")> integer;       // 别名：InputScalar<Id,std::int32_t>
integer.name = "整数";
integer.value = &intVal;

SliderF<Id("vol")> vol;            // 浮点滑块
vol.name = "滑块";
vol.value = &volValue;             // 可选 vol.mn / vol.mx / vol.format

DragF<Id("drag")> drag;            // 拖拽数值
drag.name = "拖拽";
drag.value = &dragValue;
```

需要动态长度字符串时用 `InputTextString`；多行输入用 `InputTextMultiline<Id, N>`。
输入选项统一走位标志：`inputtextflags::CharsDecimal`、`inputtextflags::AllowTabInput` …

## 显示类

```cpp
LabelText<Id("lbl")> lbl;            // name + value（或 valueFn 每帧拉取）
lbl.name = "状态";
lbl.valueFn = [&] { return std::to_string(frameIndex); };

Label<Id("text")> text;              // 单字符串
text.text = "文本";
text.textColor = ColorSlot::TextLink;   // 可选：主题色槽

TextColored<Id("tc")> tc;            // 彩色文本
tc.text = "彩色";
tc.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);

ProgressBar<Id("bar")> bar;
bar.fraction = &frac;                // 或 bar.fractionFn = [&] { return anim; }
bar.overlay = "进度";

PlotLines<Id("plot")> plot;          // 折线图：数据是长期存活的 vector<float>
plot.name = "曲线";
plot.values = &history;              // 或 valuesFn 每帧生成
```

## 容器类

```cpp
SubWindow<Id("sub"), Label<Id("sl")>> sub;   // 可滚动子窗口
sub.idname = "sub";
sub.height = 220.0f;
sub.border = true;

TabBar<Id("tabs"),                        // 编译期页签
    Tab<Id("t1"), Label<Id("tl")>>,
    Tab<Id("t2"), Label<Id("t2l")>>> tabs;
tabs.idname = "tabs";
tabs.at<Id("t1")>().title = "第一页";        // 页标题

Collapsing<Id("coll"), Label<Id("cl")>> coll;   // 折叠面板
coll.title = "折叠面板";
coll.defaultOpen = true;

Tree<Id("tree"), Label<Id("leaf")>> tree;       // 树节点（展开才绘制子项）
tree.title = "树节点";
tree.defaultOpen = true;
```

页签内容区的显隐归 `TabBar` 所有（每帧按 `active` 下发）；应用要隐藏整页用
`Tab::open`（关闭钮语义）或把该页从树里去掉，不要自己 `setVisible(Tab)`。

## 弹窗类

```cpp
bool modalOpen = false;

Popup<Id("pop"), Label<Id("pl")>> pop;
pop.open = true;          // bool 值：置 true 请求打开，绘制时消费并清回 false
pop.idname = "myPopup";   // 需要与 OpenPopup 的 ID 对应时显式设

PopupModal<Id("modal"), Label<Id("ml")>> modal;
modal.idname = "myModal";
modal.windowOpen = &modalOpen;   // 非空：显示原生关闭钮并回写
```

弹窗内子项按流式排布（`drawFlow`），不需要外层再包 `VBox`；
关闭当前弹窗用 `Mk::wg2::closePopup()`（旧 `ImGui::CloseCurrentPopup()` 的框架入口）。

## 表格类

```cpp
// 数据驱动：headers + rows（都必须是长期存活的存储）
const char* const kHeaders[] = {"名称", "数值"};
std::vector<std::vector<std::string>> rows = {{"alpha", "1"}, {"beta", "2"}};

TextTable<Id("tt")> tt;
tt.headers = kHeaders;         // const char* const*
tt.headerCount = 2;
tt.rows = &rows;               // const std::vector<std::vector<std::string>>*
tt.flags = tableflags::Borders | tableflags::RowBg;

// 函数式单元格
FnTable<Id("ft")> ft;
ft.headers = kHeaders;
ft.headerCount = 2;
ft.rowCount = 100;
ft.cell = [](int r, int c) { return "(" + std::to_string(r) + ", " + std::to_string(c) + ")"; };

// 行内容可提交任意控件
Table<Id("tbl")> tbl;
tbl.columns = {{"名称", tablecolflags::WidthStretch, 0.0f, 0}};
tbl.rowCount = 10;
tbl.row = [&](int r) { /* backend::TableNextColumn(); ... */ };
```

排序/多选/虚拟化见 `DataTable`、`VirtualList`；行内按钮、进度条等复杂行内容用
`Table` 的 `row` 回调直接提交控件树。

## 练习

用 `VBox` 把输入、显示、容器、弹窗各选一个控件组成页面，并全部用路径访问配置；
再给表格加一列，把 `tableflags::Resizable` 打开，拖动列宽观察 `hint()` 的变化。
