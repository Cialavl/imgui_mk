module mkui_gallery:snippets;
import std;

// 页面 Code 区展示的片段。窗口及事件示例使用 Gallery 中定义的屏幕和事件类型。

namespace gallery::snips {

// 示例代码（app）：页面 Code 区展示用

inline constexpr std::string_view kLife = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        row("buttons"_id).children(button("add"_id, "添加动态叶子"), button("remove"_id, "移除动态叶子")),
        checkBox("hide"_id), labelText("state"_id), labelText("note"_id),
        label("when_text"_id, "（setVisibleFn 控制的文本，mute 时隐藏）"),
        runtimeList("dynamic"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["buttons"_id]["remove"_id].onClick([this] { window["dynamic"_id].removeLast(); });)cpp";

inline constexpr std::string_view kPanel = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(scroll("panel"_id, sliderF("slider"_id), labelText("frames"_id)),
                                      label("note"_id, "面板嵌在页面内独立滚动，菜单栏固定在主窗口顶部。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["panel"_id].height = 110.0f;)cpp";

inline constexpr std::string_view kTheme = R"(auto theme = Mk::wg2::Theme::dark().withAccent({1, 0, 0, 1});
win.events().emit(Mk::ThemeChanged{theme});
// 主窗口换肤后，未单独设置主题的 Inspector 自动跟随。)";

inline constexpr std::string_view kMultiWindow = R"(auto& engine = Mk::engine();
auto gallery = engine.create<GalleryScreen>("Gallery");
auto inspector = gallery.createChild<InspectorScreen>("Inspector", Mk::Floating().size(420, 640).center());
bindGallery(gallery, inspector);
gallery.show();
inspector.show();
return engine.run();)";

inline constexpr std::string_view kFile = R"(// dialog 是页面成员，在 configure(win) 中注册一次回调。
win.watchFileDialog(dialog, [this](Mk::wg2::FileDialog::Result result) {
    if (result.status == Mk::wg2::FileDialog::Status::Selected)
        readFileAsync(std::move(result.path));
});
window["open"_id].onClick([this] {
    dialog.open("Open File", {{"Text", "*.txt"}, {"All", "*.*"}});
});)";

inline constexpr std::string_view kFnRender = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        drawWith("fnView"_id, [] { Mk::wg2::backend::ProgressBar(0.42f, {-1, 0}); }),
        label("note"_id, "上方进度条用 backend 绘制函数画出，由 FnWidget 节点挂入 wg2 布局。"));
}
using View = decltype(layout())::View;)cpp";

// 示例代码（atoms）：页面 Code 区展示用

inline constexpr std::string_view kTexts = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("label"_id, "文本原子（wg2 显示文本统一 text 字段）"), textColored("colored"_id),
        textWrapped("wrapped"_id), bulletText("bullet1"_id),
        bulletText("bullet2"_id), labelText("pair"_id),
        ellipsisLabel("ellipsis"_id), separatorText("section"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["colored"_id].text = "彩色文本";
window["pair"_id].name = "属性";
window["pair"_id].value = "值";)cpp";

inline constexpr std::string_view kButton = R"(using namespace Mk::ui;
namespace CounterUI {
    auto layout() {
        return column("root"_id).children(
            button("plain"_id, "普通按钮"), label("count"_id, "0"));
    }
    using View = decltype(layout())::View;
}
struct Counter {
    int clicks{};
    CounterUI::View window;
    explicit Counter(Mk::window& w) : window(w.mountLayout(CounterUI::layout())) {
        window["plain"_id].onClick([this] {
            window["count"_id].text = std::to_string(++clicks);
        });
    }
};)";

inline constexpr std::string_view kInputText = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(inputText<128>("big"_id), labelText("echo"_id),
                                      inputText<64>("small"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["big"_id].setText("初始值");
window["echo"_id].valueFn = [this] { return window["big"_id].c_str(); };)cpp";

inline constexpr std::string_view kInputNum = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(inputInt("i"_id), inputFloat("f"_id),
                                      inputDouble("d"_id), inputInt2("iv2"_id),
                                      inputFloat2("fv2"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["i"_id].value = &iVal;
window["f"_id].value = &fVal;)cpp";

inline constexpr std::string_view kDrag = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(dragF("dragF"_id), dragI("dragI"_id),
                                      sliderF("slideF"_id), sliderInt("slideI"_id),
                                      sliderAngle("slideA"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["dragF"_id].speed = 0.01f;
window["slideF"_id].value = &volume;)cpp";

inline constexpr std::string_view kSelect = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(checkBox("check"_id), radioButton("radio"_id),
                                      radioGroup("group"_id), combo("combo"_id),
                                      listBox("list"_id), selectable("row"_id),
                                      checkboxFlags("bit1"_id),
                                      checkboxFlags("bit2"_id),
                                      checkboxFlags("bit3"_id), labelText("bits"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["check"_id].name = "静音";
window["check"_id].checked = &mute;)cpp";

inline constexpr std::string_view kFeedback = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(progressBar("bar1"_id), progressBar("bar2"_id),
                                      plotLines("plot"_id), separator("sep"_id),
                                      separatorText("section"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["bar2"_id].fraction = &volume;)cpp";

inline constexpr std::string_view kColor = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(colorEdit3("rgb"_id), colorEdit4("rgba"_id),
                                      collapsing("collapsing"_id, row("pickRow"_id).children(colorPicker3("pick3"_id), colorPicker4("pick4"_id))));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["rgb"_id].color = &rgb;
window["collapsing"_id]["pickRow"_id]["pick3"_id].color = &rgb;)cpp";

// 示例代码（containers）：页面 Code 区展示用

inline constexpr std::string_view kContainers = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        overlay("overlay"_id)
            .children(button("overlayButton"_id, "叠放按钮"),
                      offset("overlayOffset"_id, label("overlayLabel"_id, ""))),
        collapsing("collapsing"_id, label("collLabel"_id, "")),
        tree("tree"_id, label("leaf1"_id, ""), label("leaf2"_id, "")),
        scroll("sub"_id, label("subLabel"_id, "")));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["overlay"_id]["overlayOffset"_id].dxEm = 7.5f;)cpp";

inline constexpr std::string_view kTabBar = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        row("row"_id).children(
            scroll("side"_id, label("sideText"_id, "")),
            tabBar("tabs"_id,
                tab("tab1"_id, label("text1"_id, ""), button("next1"_id, "")),
                tab("tab2"_id, label("text2"_id, "")), tabItemButton("cycle"_id))),
        label("foot"_id, "条与内容都从控件矩形推出坐标：不会跨列、也不会被左侧导航遮住。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
auto& tabs = window["row"_id]["tabs"_id];
tabs["tab1"_id].title = "页一";
tabs.select(1);)cpp";

inline constexpr std::string_view kTable = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(textTable("data"_id), fnTable("fn"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["fn"_id].cell = [](int r, int c) { return std::format("{},{}", r, c); };)cpp";

// 示例代码（core）：页面 Code 区展示用

inline constexpr std::string_view kBase = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("l1"_id, "布局函数描述控件树"),
        label("l2"_id, "窗口持有控件，屏幕保存 View"),
        label("l3"_id, "window[\"a\"_id][\"b\"_id] 逐层检查路径"),
        label("l4"_id, "运行时增删的部分使用 RuntimeList、RuntimeTabs 或 RuntimeGrid"),
        button("btn"_id, "点我看看行为"), labelText("clicks"_id));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["btn"_id].onClick([this] { ++clicks; });
window["clicks"_id].valueFn = [this] { return std::to_string(clicks); };)cpp";

inline constexpr std::string_view kSplit = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "分格演示：SplitH 权重分割 / SplitV 垂直分割 / Wrap 换行 / Grid 网格"),
        row("splitH"_id).children(label("sfA"_id, ""), label("sfB"_id, ""), label("sfC"_id, "")),
        column("splitV"_id).children(label("svA"_id, ""), label("svB"_id, "")),
        wrap("wrap"_id, label("wA"_id, ""), label("wB"_id, ""), label("wC"_id, ""), label("wD"_id, "")),
        grid("grid"_id, label("g00"_id, ""), label("g01"_id, ""), label("g02"_id, ""), label("g10"_id, ""), label("g11"_id, ""), label("g12"_id, "")));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
setStretch(window["splitH"_id]["sfB"_id], 2.0f);)cpp";

// 示例代码（deco）：页面 Code 区展示用

inline constexpr std::string_view kDeco = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        tooltip("tip"_id, label("tipTarget"_id, "")),
        colored("colored"_id, label("coloredText"_id, "")),
        indent("indent"_id, label("indentText"_id, "")),
        itemWidth("width"_id, dragF("drag"_id)),
        label("whenText"_id, "setVisibleFn 控制的文本，返回 false 时不渲染不占位。"),
        colored("styled"_id, button("styledBtn"_id, "")),
        button("disabled"_id, "禁用按钮（state.enabled=false）"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["tip"_id].text = "提示";
window["indent"_id].amount = 24.0f;)cpp";

// 示例代码（layout）：页面 Code 区展示用

inline constexpr std::string_view kLayout = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "布局步骤：hint（计算尺寸）→ draw（求解并递归子节点）"),
        row("row"_id).children(
            column("col"_id).children(sliderF("volume"_id), checkBox("mute"_id)),
            column("rightCol"_id).children(label("right"_id, "H 行右格"))),
        label("note"_id, "布局数据约束：子控件在父容器内，路径访问全程一致。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
auto& left = window["row"_id]["col"_id];
left["volume"_id].value = &volume;
left["mute"_id].checked = &mute;)cpp";

inline constexpr std::string_view kLayoutBasic = R"(using namespace Mk::ui;
auto layout() { return column("root"_id).margin(0).spacing(8).children(
    row("row"_id).children(button("a"_id, "左"), button("b"_id, "右")),
    label("note"_id, "随窗口宽度调整"));
}
using View = decltype(layout())::View;)";

inline constexpr std::string_view kLayoutSize = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "同一行三种策略：固定 170 / 期望 200 / 吃掉剩余"),
        row("row1"_id).children(button("fixed"_id, "fixedW = 170"), button("pref"_id, "prefW = 200"),
                                button("stretch"_id, "stretch = 1")),
        row("row2"_id).children(button("em"_id, "prefWEm = 9（跟字号）"), label("fixedH"_id, "固定高 48"),
                                button("max"_id, "maxW = 120（可被压缩）")),
        label("note"_id, "在主题页切换字号 18/24，em 宽度会跟着变，像素值不变。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
setSizeOverrides(window["row1"_id]["fixed"_id], {.fixedW = 170.0f});)cpp";

inline constexpr std::string_view kLayoutGrid = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "Grid：3 列 × 2 行，列宽均分"),
        grid("grid"_id, button("g0"_id, ""), button("g1"_id, ""), button("g2"_id, ""),
            button("g3"_id, ""), button("g4"_id, ""), button("g5"_id, "")),
        label("wrapTitle"_id, "Wrap：宽度不够自动换行（拖窄窗口看效果）"),
        wrap("wrap"_id, button("w0"_id, ""), button("w1"_id, ""), button("w2"_id, ""),
            button("w3"_id, ""), button("w4"_id, ""), button("w5"_id, "")),
        label("ovTitle"_id, "Overlay：文字在底层，按钮用 Offset 浮在上面"),
        overlay("ov"_id).children(label("ovBase"_id, ""), offset("ovOff"_id, button("ovBtn"_id, ""))),
        label("note"_id, "复杂布局 = 这些容器随意嵌套，用 window[键][子键] 逐层访问。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["grid"_id].cols = 3;
window["ov"_id]["ovOff"_id].dxEm = 9.0f;)cpp";

inline constexpr std::string_view kLayoutRuntime = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "点击添加：新项进入下方滚动区；删除总是移除末项"),
        row("bar"_id).children(button("add"_id, "添加一项"), button("del"_id, "删除末项"),
                               labelText("count"_id)),
        scroll("zone"_id, runtimeList("list"_id)),
        label("note"_id,
              "项是 Label<Id(\"item\")> 的实例（同一类型、不同 idname），由 AnyWidget 统一持有。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["bar"_id]["del"_id].onClick([this] { window["zone"_id]["list"_id].removeLast(); });)cpp";

inline constexpr std::string_view kLayoutDynamic = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("intro"_id, "左边网格加卡片、右边页签加页；窗口变窄时网格自动压列宽"),
        row("bar"_id).children(button("addTile"_id, "网格 +1"), button("addTab"_id, "页签 +1"),
                               button("clearTiles"_id, "清空网格")),
        row("body"_id).children(scroll("gridZone"_id, runtimeGrid("grid"_id)), scroll("tabZone"_id, runtimeTabs("tabs"_id))),
        label("note"_id, "两个容器都是 wg2 的动态层（AnyWidget 类型擦除），静态树其余部分完全不受影响。"));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["gridZone"_id]["grid"_id].cols = 2;)cpp";

// 示例代码（popup_color）：页面 Code 区展示用

inline constexpr std::string_view kPopup = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        row("buttons"_id)
            .children(button("popBtn"_id, "打开普通弹窗"), button("modalBtn"_id, "打开模态弹窗")),
        label("note"_id, "模态弹窗阻挡主窗口交互，普通弹窗可随处关闭。"), popup("pop"_id, label("popText"_id, "")),
        popupModal("modal"_id, label("modalText"_id, ""), button("modalClose"_id, "")));
}
using View = decltype(layout())::View;

// 屏幕成员 View window 挂载完成后，在构造函数体中绑定。
using namespace Mk::ui;
window["buttons"_id]["popBtn"_id].onClick([this] { window["pop"_id].open = true; });)cpp";
} // namespace gallery::snips
