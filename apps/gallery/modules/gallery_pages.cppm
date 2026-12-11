export module mkui_gallery:pages;
import std;
import mkui;
import :app;
import :snippets;

// 分区 :pages —— 30 个演示页（一页一个自包含 struct，自己持有演示数据）。
//
// 依赖：:app（菜单事件 ToggleInspector/OpenFile、检查器窗口类型）、:snippets（Code 区示例）。
// 页面只写 Mk::wg2 框架调用；目录分组 = 侧栏分组，注册表在 :content 的 DemoPages。
// 页面头原先互相包含 demo_page.h 只为拿 using namespace Mk::wg2 与 snips 字符串，
// 迁入分区后由本文件统一给出（不再有头文件包含环）。

using namespace Mk::wg2;   // 页面代码沿用 wg2 名字（导出接口里不放 using-directive）

export namespace gallery {

// p0 基础：wg2 直接 struct 控件树


namespace ui = Mk::wg2;   // 本文件用短名


struct PageBase {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "基础：wg2 直接 struct 控件";
	static constexpr const char* desc  = "wg2 不再使用 Control<Self> 外壳和 Node 成员；控件就是 template struct，"
"静态树由 VBox<Id(\"...\"), ...> 编译期组合，字符串路径访问。";
	static constexpr std::string_view code = snips::kBase;

using Root = ui::VBox<
ui::Id("root"),
ui::Label<ui::Id("l1")>,
ui::Label<ui::Id("l2")>,
ui::Label<ui::Id("l3")>,
ui::Label<ui::Id("l4")>,
ui::Button<ui::Id("btn")>,
ui::LabelText<ui::Id("clicks")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	int clicks = 0;

PageBase() {


root.at<ui::Id("l1")>().text = "wg2：普通控件是直接模板 struct";
root.at<ui::Id("l2")>().text = "VBox<Id(\"root\"), A, B, C> 编译期组合整棵树";
root.at<ui::Id("l3")>().text = "at<Id(\"a\"), Id(\"b\")>() 字符串路径访问";
root.at<ui::Id("l4")>().text = "动态能力仅在 RuntimeList/RuntimeTabs/RuntimeGrid 中 opt-in";
auto& w_btn = root.at<ui::Id("btn")>();
w_btn.label = "点我看看行为";
w_btn.onClick = [&] { ++clicks; };
auto& w_clicks = root.at<ui::Id("clicks")>();
w_clicks.name = "点击次数";
w_clicks.valueFn = [&] { return std::to_string(clicks); };

}

};

// p1 基础：生命周期（ui::RuntimeList 动态叶子 + setVisibleFn 隐藏）



namespace ui = Mk::wg2;   // 本文件用短名


struct PageLifecycle {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "基础：生命周期";
	static constexpr const char* desc  = "wg2 静态树没有全局 Node 状态机；动态叶子通过 RuntimeList opt-in，"
"setVisibleFn 负责显示/隐藏。";
	static constexpr std::string_view code = snips::kLife;

using Root = ui::VBox<
ui::Id("root"),
ui::HBox<ui::Id("buttons"),
ui::Button<ui::Id("add")>,
ui::Button<ui::Id("remove")>
>,
ui::CheckBox<ui::Id("hide")>,
ui::LabelText<ui::Id("state")>,
ui::LabelText<ui::Id("note")>,
ui::Label<ui::Id("when_text")>,
ui::RuntimeList<ui::Id("dynamic")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	bool mute = false;

PageLifecycle() {


auto& w_add = root.at<ui::Id("buttons"), ui::Id("add")>();
w_add.label = "添加动态叶子";
w_add.onClick = [&] {
auto label = std::make_unique<ui::Label<ui::Id("leaf")>>(
"动态叶子（wg2 RuntimeList 项）");
ui::AnyWidget any = ui::AnyWidget::own(std::move(label));
any.idname = "lifeLeaf";
root.at<ui::Id("dynamic")>().add(std::move(any));
};
auto& w_remove = root.at<ui::Id("buttons"), ui::Id("remove")>();
w_remove.label = "移除动态叶子";
w_remove.onClick = [&] {
root.at<ui::Id("dynamic")>().removeLast();
};
auto& w_hide = root.at<ui::Id("hide")>();
w_hide.name = "隐藏叶子（setVisibleFn 返回 false）";
w_hide.checked = &mute;
auto& w_state = root.at<ui::Id("state")>();
w_state.name = "叶子状态";
w_state.valueFn = [this] {
return root.at<ui::Id("dynamic")>().size()
? std::string("有叶子")
: std::string("无叶子");
};
auto& w_note = root.at<ui::Id("note")>();
w_note.name = "说明";
w_note.value = "勾选：setVisibleFn 控制控件隐藏/恢复。";
root.at<ui::Id("when_text")>().text = "（setVisibleFn 控制的文本，mute 时隐藏）";

	Mk::wg2::setVisibleFn(root.at<ui::Id("when_text")>(), [&] { return !mute; });
}


};

// p2 布局：HBox 嵌 VBox（编译期布局组合演示）


namespace ui = Mk::wg2;   // 本文件用短名

// —— 一列音量 + 一列标签，组装成一行 ——
using VolumeColumn = ui::VBox<ui::Id("col"),
	ui::SliderF<ui::Id("volume")>,
	ui::CheckBox<ui::Id("mute")>>;

using RightColumn = ui::VBox<ui::Id("rightCol"),
	ui::Label<ui::Id("right")>>;   // 同套一层 VBox：与左列共享内边距，同一行才对得齐

using ControlRow = ui::HBox<ui::Id("row"), VolumeColumn, RightColumn>;

struct PageLayout {
	static constexpr const char* title = "布局：编译期 HBox/VBox 嵌套";
	static constexpr const char* desc  = "wg2 静态布局 = VBox/HBox/Grid/Wrap/SplitH/SplitV/Overlay 模板容器。"
		"本页 = HBox 嵌 VBox，子节点经模板参数传入，布局嵌布局自然递归。";
	static constexpr std::string_view code = snips::kLayout;

	// 根只列结构：说明 / 控制行 / 注解
	using Root = ui::VBox<ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		ControlRow,
		ui::Label<ui::Id("note")>>;

	Root root;

	// 本页自己的数据
	float volume = 0.6f;
	bool mute = false;

	PageLayout() {
		root.at<ui::Id("intro")>().text = "布局步骤：hint（计算尺寸）→ draw（求解并递归子节点）";

		auto& w_volume = root.at<ui::Id("row"), ui::Id("col"), ui::Id("volume")>();
		w_volume.name = "音量";
		w_volume.value = &volume;

		auto& w_mute = root.at<ui::Id("row"), ui::Id("col"), ui::Id("mute")>();
		w_mute.name = "静音";
		w_mute.checked = &mute;

		root.at<ui::Id("row"), ui::Id("rightCol"), ui::Id("right")>().text = "H 行右格";
		root.at<ui::Id("note")>().text = "布局数据约束：子控件在父容器内，路径访问全程一致。";
	}
};

// p3 分格模式：ui::SplitH/ui::SplitV/ui::Wrap/ui::Grid（wg2 编译期布局）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageSplit {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "分格模式";
	static constexpr const char* desc  = "wg2 SplitH/SplitV 是 HBox/VBox 别名；stretch 与 fixed size 由 setStretch/sizeOf 设置。"
"Wrap 换行、Grid 固定列网格。";
	static constexpr std::string_view code = snips::kSplit;

using Root = ui::VBox<
ui::Id("root"),
ui::Label<ui::Id("intro")>,
ui::SplitH<ui::Id("splitH"),
ui::Label<ui::Id("sfA")>,
ui::Label<ui::Id("sfB")>,
ui::Label<ui::Id("sfC")>
>,
ui::SplitV<ui::Id("splitV"),
ui::Label<ui::Id("svA")>,
ui::Label<ui::Id("svB")>
>,
ui::Wrap<ui::Id("wrap"),
ui::Label<ui::Id("wA")>,
ui::Label<ui::Id("wB")>,
ui::Label<ui::Id("wC")>,
ui::Label<ui::Id("wD")>
>,
ui::Grid<ui::Id("grid"),
ui::Label<ui::Id("g00")>,
ui::Label<ui::Id("g01")>,
ui::Label<ui::Id("g02")>,
ui::Label<ui::Id("g10")>,
ui::Label<ui::Id("g11")>,
ui::Label<ui::Id("g12")>
>
>;

	Root root;

PageSplit() {


root.at<ui::Id("intro")>().text = "分格演示：SplitH 权重分割 / SplitV 垂直分割 / Wrap 换行 / Grid 网格";
auto& w_sfA = root.at<ui::Id("splitH"), ui::Id("sfA")>();
w_sfA.text = "fixed 160";
Mk::wg2::sizeOf(w_sfA).fixedW = 160.0f;
auto& w_sfB = root.at<ui::Id("splitH"), ui::Id("sfB")>();
w_sfB.text = "stretch 1";
Mk::wg2::setStretch(w_sfB, 1.0f);
auto& w_sfC = root.at<ui::Id("splitH"), ui::Id("sfC")>();
w_sfC.text = "stretch 2";
Mk::wg2::setStretch(w_sfC, 2.0f);

auto& w_svA = root.at<ui::Id("splitV"), ui::Id("svA")>();
w_svA.text = "fixed 44";
Mk::wg2::sizeOf(w_svA).fixedH = 44.0f;
auto& w_svB = root.at<ui::Id("splitV"), ui::Id("svB")>();
w_svB.text = "VSplit stretch";
Mk::wg2::setStretch(w_svB, 1.0f);

root.at<ui::Id("wrap"), ui::Id("wA")>().text = "换行一";
root.at<ui::Id("wrap"), ui::Id("wB")>().text = "换行二（较长项）";
root.at<ui::Id("wrap"), ui::Id("wC")>().text = "换行三";
root.at<ui::Id("wrap"), ui::Id("wD")>().text = "换行四";

root.at<ui::Id("grid")>().cols = 3;
root.at<ui::Id("grid"), ui::Id("g00")>().text = "格 0-0";
root.at<ui::Id("grid"), ui::Id("g01")>().text = "格 0-1";
root.at<ui::Id("grid"), ui::Id("g02")>().text = "格 0-2";
root.at<ui::Id("grid"), ui::Id("g10")>().text = "格 1-0";
root.at<ui::Id("grid"), ui::Id("g11")>().text = "格 1-1";
root.at<ui::Id("grid"), ui::Id("g12")>().text = "格 1-2";

}

};

// 停靠布局：分割树 + 页签组 + 拖拽停靠（DockSpace）
struct PageDock {
	static constexpr const char* title = "停靠布局";
	static constexpr const char* desc  = "DockSpace：分割树 + 页签组；拖页签合并、拖四边停靠、拖分隔条调比例。";
	static constexpr std::string_view code = R"(
Mk::wg2::DockSpace dock;
int viewport = dock.addPanel("视口", [](const Rect& r){ ... });
int scene    = dock.addPanel("层级", [](const Rect& r){ ... });
int props    = dock.addPanel("属性", [](const Rect& r){ ... });
dock.dockPanel(scene, dock.root(), DockEdge::Left);
dock.dockPanel(props, dock.leafOf(viewport), DockEdge::Right);
)";

	// 固定尺寸宿主：演示区域里给停靠区一个确定的大小
	struct DockHost {
		static constexpr auto id = Mk::wg2::Id("dockHost");
		Mk::wg2::DockSpace dock;

		Mk::wg2::Size hint(const Mk::wg2::Size& avail) const {
			return Mk::wg2::Size{avail.w > 0.0f ? avail.w : 720.0f, 420.0f};
		}
		Mk::wg2::ChromeSlot chromeSlot{};   // 内嵌状态槽（进树的节点必须有）

		void draw(const Mk::wg2::Rect& r) {
			const float w = std::min(r.w > 0.0f ? r.w : 720.0f, 900.0f);
			const float h = std::min(r.h > 0.0f ? r.h : 420.0f, 420.0f);
			dock.draw(Mk::wg2::Rect{r.x, r.y, w, h});
		}
	};

	DockHost root;

	PageDock() {
		const int viewport = root.dock.addPanel("视口", [](const Mk::wg2::Rect&) {
			Mk::wg2::backend::TextUnformatted("Viewport");
			Mk::wg2::backend::TextDisabled("拖页签到别处，或拖到叶子四边停靠");
		});
		const int scene = root.dock.addPanel("层级", [](const Mk::wg2::Rect&) {
			for (int i = 0; i < 8; ++i) Mk::wg2::backend::TextRaw(std::format("Node {}", i));
		});
		const int props = root.dock.addPanel("属性", [](const Mk::wg2::Rect&) {
			Mk::wg2::backend::TextUnformatted("Inspector");
			Mk::wg2::backend::TextDisabled("分隔条可拖动；页签可拖走");
		});
		root.dock.dockPanel(scene, root.dock.root(), Mk::wg2::DockEdge::Left);
		root.dock.dockPanel(props, root.dock.leafOf(viewport), Mk::wg2::DockEdge::Right);
	}
};

// p4 文本显示：ui::Label/ui::TextColored/ui::TextWrapped/ui::BulletText/ui::LabelText/ui::EllipsisLabel/ui::SeparatorText


namespace ui = Mk::wg2;   // 本文件用短名


struct PageText {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "文本显示";
	static constexpr const char* desc  = "wg2 显示控件直接使用 Label/TextColored/TextWrapped/BulletText/"
"LabelText/EllipsisLabel/SeparatorText。";
	static constexpr std::string_view code = snips::kTexts;

using Root = ui::VBox<
ui::Id("root"),
ui::Label<ui::Id("label")>,
ui::TextColored<ui::Id("colored")>,
ui::TextWrapped<ui::Id("wrapped")>,
ui::BulletText<ui::Id("bullet1")>,
ui::BulletText<ui::Id("bullet2")>,
ui::LabelText<ui::Id("pair")>,
ui::EllipsisLabel<ui::Id("ellipsis")>,
ui::SeparatorText<ui::Id("section")>
>;

	Root root;

PageText() {


root.at<ui::Id("label")>().text = "文本原子（wg2 显示文本统一 text 字段）";
auto& w_colored = root.at<ui::Id("colored")>();
w_colored.text = "彩色文本（TextColored）";
w_colored.color = Mk::wg2::Vec4(1.0f, 0.8f, 0.2f, 1.0f);
root.at<ui::Id("wrapped")>().text = "自动换行的长文本：wg2 原子控件语义与原生控件一致，数据+函数在控件内部。";
root.at<ui::Id("bullet1")>().text = "圆点项一";
root.at<ui::Id("bullet2")>().text = "圆点项二";
auto& w_pair = root.at<ui::Id("pair")>();
w_pair.name = "属性";
w_pair.value = "值";
root.at<ui::Id("ellipsis")>().text = "EllipsisLabel：路径/长文本自动截断加省略号（侧栏/路径等窄空间专用）";
root.at<ui::Id("section")>().name = "分隔标题";

}

};

// p5 按钮图片：ui::Button/ui::ImageButton/ui::Image（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageButton {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "按钮与图片";
	static constexpr const char* desc  = "wg2 Button（onClick）/ ImageButton / Image（不设纹理时用引擎默认棋盘）。";
	static constexpr std::string_view code = snips::kButton;

using Root = ui::VBox<
ui::Id("root"),
ui::Button<ui::Id("plain")>,
ui::Button<ui::Id("count")>,
ui::ImageButton<ui::Id("imgbtn")>,
ui::LabelText<ui::Id("clicks")>,
ui::HBox<ui::Id("imageRow"),
ui::Image<ui::Id("imageA")>,
ui::Image<ui::Id("imageB")>
>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	int clicks = 0;
	int imgBtnClicks = 0;

PageButton() {


auto& w_plain = root.at<ui::Id("plain")>();
w_plain.label = "普通按钮";
w_plain.onClick = [&] { ++clicks; };
auto& w_count = root.at<ui::Id("count")>();
w_count.label = "计数按钮";
w_count.onClick = [&] { clicks += 10; };
auto& w_imgbtn = root.at<ui::Id("imgbtn")>();
w_imgbtn.size = Mk::wg2::Vec2(96, 96);   // 纹理留空 → 引擎默认棋盘
w_imgbtn.onClick = [&] { ++imgBtnClicks; };
auto& w_clicks = root.at<ui::Id("clicks")>();
w_clicks.name = "图片按钮点击";
w_clicks.valueFn = [&] { return std::to_string(imgBtnClicks); };

}

};

// p6 文本输入：InputText<N>（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageInput {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "文本输入";
	static constexpr const char* desc  = "wg2 InputText<N>（N = 缓冲容量）编辑内部文本；name 作标签；setName 写入内容。";
	static constexpr std::string_view code = snips::kInputText;

using Root = ui::VBox<
ui::Id("root"),
InputText<ui::Id("big"), 128>,
ui::LabelText<ui::Id("echo")>,
InputText<ui::Id("small"), 64>
>;

	Root root;

PageInput() {


auto& w_big = root.at<ui::Id("big")>();
w_big.name = "文本（128 字符）";
w_big.setName("hello");
auto& w_echo = root.at<ui::Id("echo")>();
w_echo.name = "内容回显";
w_echo.valueFn = [this] {
return root.at<ui::Id("big")>().c_str();
};
root.at<ui::Id("small")>().name = "短文本输入（64 字符）";

}

};

// p7 数值输入：ui::InputInt/Float/Double + vec2（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageNumber {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "数值输入";
	static constexpr const char* desc  = "wg2 InputInt/Float/Double 与 vec2 变体（std::array<T,2>* 绑定）。数值直接写回外部变量。";
	static constexpr std::string_view code = snips::kInputNum;

using Root = ui::VBox<
ui::Id("root"),
ui::InputInt<ui::Id("i")>,
ui::InputFloat<ui::Id("f")>,
ui::InputDouble<ui::Id("d")>,
ui::InputInt2<ui::Id("iv2")>,
ui::InputFloat2<ui::Id("fv2")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	int iVal = 42;
	float fVal = 3.14f;
	double dVal = 2.718;
	std::array<int, 2> iv{10, 20};
	std::array<float, 2> fv{1.5f, 2.5f};

PageNumber() {


root.at<ui::Id("i")>().name = "整数";    root.at<ui::Id("i")>().value = &iVal;
root.at<ui::Id("f")>().name = "浮点";    root.at<ui::Id("f")>().value = &fVal;
root.at<ui::Id("d")>().name = "双精度";  root.at<ui::Id("d")>().value = &dVal;
root.at<ui::Id("iv2")>().name = "ivec2"; root.at<ui::Id("iv2")>().value = &iv;
root.at<ui::Id("fv2")>().name = "vec2";  root.at<ui::Id("fv2")>().value = &fv;

}

};

// p8 拖拽滑块：ui::DragF/ui::DragI/ui::SliderF/ui::SliderInt/ui::SliderAngle（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageDrag {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "拖拽与滑块";
	static constexpr const char* desc  = "wg2 DragF/DragI（speed/mn/mx）与 SliderF/SliderInt/SliderAngle（角度转弧度）。值直接写回外部变量。";
	static constexpr std::string_view code = snips::kDrag;

using Root = ui::VBox<
ui::Id("root"),
ui::DragF<ui::Id("dragF")>,
ui::DragI<ui::Id("dragI")>,
ui::SliderF<ui::Id("slideF")>,
ui::SliderInt<ui::Id("slideI")>,
ui::SliderAngle<ui::Id("slideA")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	float drag = 0.5f;
	int dragInt = 100;
	int slideI = 50;
	float angle = 0.785f;
	float volume = 0.6f;

PageDrag() {


auto& w_dragF = root.at<ui::Id("dragF")>();
w_dragF.name = "拖拽f";  root.at<ui::Id("dragF")>().value = &drag;
w_dragF.speed = 0.01f;
root.at<ui::Id("dragI")>().name = "拖拽i";  root.at<ui::Id("dragI")>().value = &dragInt;
root.at<ui::Id("slideF")>().name = "滑块f"; root.at<ui::Id("slideF")>().value = &volume;
root.at<ui::Id("slideI")>().name = "滑块i"; root.at<ui::Id("slideI")>().value = &slideI;
root.at<ui::Id("slideA")>().name = "角度";  root.at<ui::Id("slideA")>().valueRad = &angle;

}

};

// p9 选择控件：ui::CheckBox/ui::RadioButton/ui::RadioGroup/ui::Combo/ui::ListBox/ui::Selectable/ui::CheckboxFlags（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageSelect {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "选择控件";
	static constexpr const char* desc  = "wg2 CheckBox/RadioButton/RadioGroup/Combo/ListBox/Selectable/CheckboxFlags。"
"items 数组需长寿命（static constexpr）。";
	static constexpr std::string_view code = snips::kSelect;

using Root = ui::VBox<
ui::Id("root"),
ui::CheckBox<ui::Id("check")>,
ui::RadioButton<ui::Id("radio")>,
ui::RadioGroup<ui::Id("group")>,
ui::Combo<ui::Id("combo")>,
ui::ListBox<ui::Id("list")>,
ui::Selectable<ui::Id("row")>,
ui::CheckboxFlags<ui::Id("bit1")>,
ui::CheckboxFlags<ui::Id("bit2")>,
ui::CheckboxFlags<ui::Id("bit3")>,
ui::LabelText<ui::Id("bits")>
>;

	Root root;

	static constexpr const char* kItems[] = {"Option A", "Option B", "Option C"};

	// 本页自己的数据（不共享、不依赖外部状态容器）
	bool mute = false;
	bool radioBool = false;
	int radio = 1, comboSel = 0, listSel = 0;
	bool rowSel = false;
	int bitFlags = 0b101;

PageSelect() {


auto& w_check = root.at<ui::Id("check")>();
w_check.name = "勾选";
w_check.checked = &mute;
auto& w_radio = root.at<ui::Id("radio")>();
w_radio.name = "单选（布尔）";
w_radio.active = &radioBool;
auto& w_group = root.at<ui::Id("group")>();
w_group.items = kItems;
w_group.count = 3;
w_group.current = &radio;
auto& w_combo = root.at<ui::Id("combo")>();
w_combo.name = "下拉";
w_combo.current = &comboSel;
w_combo.items = kItems;
w_combo.count = 3;
auto& w_list = root.at<ui::Id("list")>();
w_list.name = "列表";
w_list.current = &listSel;
w_list.items = kItems;
w_list.count = 3;
auto& w_row = root.at<ui::Id("row")>();
w_row.name = "可选中行";
w_row.selected = &rowSel;
root.at<ui::Id("bit1")>().name = "位A"; root.at<ui::Id("bit1")>().flags = &bitFlags; root.at<ui::Id("bit1")>().mask = 1;
root.at<ui::Id("bit2")>().name = "位B"; root.at<ui::Id("bit2")>().flags = &bitFlags; root.at<ui::Id("bit2")>().mask = 2;
root.at<ui::Id("bit3")>().name = "位C"; root.at<ui::Id("bit3")>().flags = &bitFlags; root.at<ui::Id("bit3")>().mask = 4;
root.at<ui::Id("bits")>().name = "位标志";

	root.at<ui::Id("bits")>().valueFn = [&] { return "0b" + std::bitset<3>(bitFlags).to_string(); };
}


};

// p10 反馈指示：ui::ProgressBar/ui::PlotLines/ui::Separator/ui::SeparatorText（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageFeedback {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "反馈与指示";
	static constexpr const char* desc  = "wg2 ProgressBar（fraction 绑定）/ PlotLines（外部 vector 只读绑定）/ Separator(Text)。";
	static constexpr std::string_view code = snips::kFeedback;

using Root = ui::VBox<
ui::Id("root"),
ui::ProgressBar<ui::Id("bar1")>,
ui::ProgressBar<ui::Id("bar2")>,
ui::PlotLines<ui::Id("plot")>,
ui::Separator<ui::Id("sep")>,
ui::SeparatorText<ui::Id("section")>
>;

	Root root;
	Mk::window* win = nullptr;   // 形参存成员，避免 [&] 捕获形参后悬垂

	// 本页自己的数据（不共享、不依赖外部状态容器）
	float volume = 0.6f;

PageFeedback(Mk::window* w = nullptr) : win(w) {


auto& w_bar1 = root.at<ui::Id("bar1")>();
w_bar1.fraction = &volume;
w_bar1.overlay = "Loading";
root.at<ui::Id("bar2")>().fraction = &volume;
root.at<ui::Id("plot")>().name = "波形历史";
// 曲线自己算：不依赖外部缓冲，也就不需要每帧填数据
	root.at<ui::Id("plot")>().valuesFn = [this]() -> const std::vector<float>& {
		static std::vector<float> buf(240);
		// 动画内容必须显式续帧：事件驱动渲染下没有输入就不会出帧，波形会停住。
		// 相位用真实时间（metrics::time()）而不是帧号：限帧/掉帧时波形速度依然稳定。
		Mk::wg2::requestFrame();
		const float t = Mk::wg2::metrics::time();
		for (std::size_t i = 0; i < buf.size(); ++i)
			buf[i] = 0.5f + 0.4f * std::sin((static_cast<float>(i) + t * 40.0f) * 0.08f);
		return buf;
	};
root.at<ui::Id("section")>().name = "分隔标题";

}

};

// p11 容器：ui::Overlay / ui::Collapsing / ui::Tree / ui::SubWindow（wg2 编译期子节点）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageContainer {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "容器控件";
	static constexpr const char* desc  = "wg2 Overlay 叠放 / Collapsing / Tree / SubWindow；子节点经模板参数编译期传入。";
	static constexpr std::string_view code = snips::kContainers;

using Root = ui::VBox<
ui::Id("root"),
ui::Overlay<ui::Id("overlay"),
ui::Button<ui::Id("overlayButton")>,
ui::Offset<ui::Id("overlayOffset"), ui::Label<ui::Id("overlayLabel")>>
>,
ui::Collapsing<ui::Id("collapsing"),
ui::Label<ui::Id("collLabel")>
>,
ui::Tree<ui::Id("tree"),
ui::Label<ui::Id("leaf1")>,
ui::Label<ui::Id("leaf2")>
>,
ui::SubWindow<ui::Id("sub"),
ui::Label<ui::Id("subLabel")>
>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	int clicks = 0;

PageContainer() {


root.at<ui::Id("overlay"), ui::Id("overlayOffset"), ui::Id("overlayLabel")>().text = "Overlay 叠放（重叠渲染）";
	// 叠放时错开：标签浮到按钮右侧，避免两段文字完全叠在一起看不清
	auto& w_overlayOffset = root.at<ui::Id("overlay"), ui::Id("overlayOffset")>();
	w_overlayOffset.dxEm = 7.5f;
	w_overlayOffset.dyEm = 0.35f;
auto& w_overlayButton = root.at<ui::Id("overlay"), ui::Id("overlayButton")>();
w_overlayButton.label = "叠放按钮";
w_overlayButton.onClick = [&] { ++clicks; };
auto& w_collapsing = root.at<ui::Id("collapsing")>();
w_collapsing.title = "折叠容器（默认展开）";
w_collapsing.defaultOpen = true;
root.at<ui::Id("collapsing"), ui::Id("collLabel")>().text = "折叠内容";
auto& w_tree = root.at<ui::Id("tree")>();
w_tree.title = "树节点（默认展开）";
w_tree.defaultOpen = true;
root.at<ui::Id("tree"), ui::Id("leaf1")>().text = "叶子一";
root.at<ui::Id("tree"), ui::Id("leaf2")>().text = "叶子二";
auto& w_sub = root.at<ui::Id("sub")>();
w_sub.idname = "subwin";
w_sub.height = 70.0f;
root.at<ui::Id("sub"), ui::Id("subLabel")>().text = "SubWindow：嵌套滚动子窗口";

}

};

// p12 标签页：ui::TabBar/ui::Tab —— 按钮页签条 + 可见内容区（不走原生页签栏）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageTab {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "标签页";
	static constexpr const char* desc  = "wg2 TabBar = 按钮页签条 + 可见内容区：条与内容都按控件矩形排，"
			"放进窄列（侧边导航右侧）也贴合页面布局；Tab::title 是页签名。";
	static constexpr std::string_view code = snips::kTabBar;

	// 左侧固定宽的「侧边导航」列 + 右侧页签列：页签条/内容都被限制在自己那一列里
	using Root = ui::VBox<
		ui::Id("root"),
		ui::HBox<ui::Id("row"),
			ui::SubWindow<ui::Id("side"), ui::Label<ui::Id("sideText")>>,
			ui::TabBar<ui::Id("tabs"),
				ui::Tab<ui::Id("tab1"),
					ui::Label<ui::Id("text1")>,
					ui::Button<ui::Id("next1")>>,
				ui::Tab<ui::Id("tab2"),
					ui::Label<ui::Id("text2")>>,
				ui::TabItemButton<ui::Id("cycle")>>
		>,
		ui::Label<ui::Id("foot")>>;

	Root root;

	PageTab() {
		// 左侧导航列：固定宽（em 换算，随字号走），让右侧页签只占剩下的一列
		auto& side = root.at<ui::Id("row"), ui::Id("side")>();
		side.idname = "tabdemo_side";
		side.height = 120.0f;
		Mk::wg2::sizeOf(side).fixedWEm = 9.0f;
		root.at<ui::Id("row"), ui::Id("side"), ui::Id("sideText")>().text = "侧边导航列（固定宽）";

		// 页签：标题在 Tab::title；内容子控件只有当前页参与布局/绘制
		auto& tabs = root.at<ui::Id("row"), ui::Id("tabs")>();
		tabs.at<ui::Id("tab1")>().title = "概览";
		tabs.at<ui::Id("tab1"), ui::Id("text1")>().text = "非当前页由 setVisible 关掉：不占布局、不响应点击。";
		auto& next = tabs.at<ui::Id("tab1"), ui::Id("next1")>();
		next.label = "切到第二页";
		next.onClick = [&tabs] { tabs.select(1); };
		tabs.at<ui::Id("tab2")>().title = "详细";
		tabs.at<ui::Id("tab2"), ui::Id("text2")>().text = "第二页内容；点条上的「+」按钮循环切页。";

		// 页签条上的按钮：只占条、不占内容区（flags & Trailing 可贴条右端）
		auto& cycle = tabs.at<ui::Id("cycle")>();
		cycle.title = "+";
		cycle.onClick = [&tabs] { tabs.select((tabs.active + 1) % tabs.pageCount()); };

		root.at<ui::Id("foot")>().text = "条与内容都从控件矩形推出坐标：不会跨列、也不会被左侧导航遮住。";
	}
};

// p13 菜单面板：SubWindow 面板（wg2 编译期子节点）


namespace ui = Mk::wg2;   // 本文件用短名（与 gallery_app.h 的壳定义同风格）

// —— 面板：滑块 + 帧计数 ——
using PanelDemo = ui::SubWindow<ui::Id("panel"),
	ui::SliderF<ui::Id("slider")>,
	ui::LabelText<ui::Id("frames")>>;

struct PageMenu {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "菜单与面板";
	static constexpr const char* desc  = "wg2 Panel = SubWindow 别名；面板内容经模板参数编译期传入。";
	static constexpr std::string_view code = snips::kPanel;

	// 根只列结构：面板 / 注解
	using Root = ui::VBox<ui::Id("root"), PanelDemo, ui::Label<ui::Id("note")>>;

	Root root;

	Mk::window* win = nullptr;   // 形参存成员，避免 [&] 捕获形参后悬垂
	float volume = 0.6f;         // 本页自己的数据

	PageMenu(Mk::window* w = nullptr) : win(w) {
		

		auto& w_panel = root.at<ui::Id("panel")>();
		w_panel.idname = "面板";
		w_panel.height = 110.0f;

		auto& w_slider = w_panel.at<ui::Id("slider")>();
		w_slider.name = "面板内滑块";
		w_slider.value = &volume;

		auto& w_frames = w_panel.at<ui::Id("frames")>();
		w_frames.name = "帧";
		w_frames.valueFn = [this] { return std::to_string((win ? win->frameIndex() : 0ull)); };

		root.at<ui::Id("note")>().text = "Panel 是浮动窗口；菜单栏是常驻点（主窗口顶部）。";

	}
};

// p14 表格：ui::TextTable/ui::FnTable（wg2）



namespace ui = Mk::wg2;   // 本文件用短名


struct PageTable {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "表格";
	static constexpr const char* desc  = "wg2 TextTable（数据驱动：外部 vector 只读绑定）；FnTable（单元回调 cell(r,c)）。";
	static constexpr std::string_view code = snips::kTable;

using Root = ui::VBox<
ui::Id("root"),
ui::TextTable<ui::Id("data")>,
ui::FnTable<ui::Id("fn")>
>;

	Root root;

	static constexpr const char* kHeaders[] = {"Name", "Value", "Note"};

	// 本页自己的数据（不共享、不依赖外部状态容器）
	std::vector<std::vector<std::string>> rows{
		{"A", "1", "data driven"},
		{"B", "2", "external vector"},
		{"C", "3", "session-local"}};

PageTable() {


auto& w_data = root.at<ui::Id("data")>();
w_data.idname = "tbl";
w_data.headers = kHeaders;
w_data.headerCount = 3;
w_data.rows = &rows;
auto& w_fn = root.at<ui::Id("fn")>();
w_fn.idname = "fn";
w_fn.headers = kHeaders;
w_fn.headerCount = 3;
w_fn.rowCount = 4;
w_fn.cell = [](int r, int c) {
return "r" + std::to_string(r) + "c" + std::to_string(c);
};

}

};

// p15 弹窗：Popup/PopupModal（控件自持 open 请求位）


namespace ui = Mk::wg2;   // 本文件用短名

// —— 按钮行 / 普通弹窗 / 模态弹窗 ——
using ActionRow = ui::HBox<ui::Id("buttons"),
	ui::Button<ui::Id("popBtn")>,
	ui::Button<ui::Id("modalBtn")>>;

using NormalPopup = ui::Popup<ui::Id("pop"),
	ui::Label<ui::Id("popText")>>;

using ModalPopup = ui::PopupModal<ui::Id("modal"),
	ui::Label<ui::Id("modalText")>,
	ui::Button<ui::Id("modalClose")>>;

struct PagePopup {
	static constexpr const char* title = "弹窗";
	static constexpr const char* desc  = "wg2 Popup/PopupModal：控件自持 open 请求位，帧内 OpenPopup 自动配对。";
	static constexpr std::string_view code = snips::kPopup;

	// 根只列结构：按钮行 / 注解 / 两种弹窗
	using Root = ui::VBox<ui::Id("root"),
		ActionRow,
		ui::Label<ui::Id("note")>,
		NormalPopup,
		ModalPopup>;

	Root root;

	PagePopup() {
		root.at<ui::Id("note")>().text = "模态弹窗阻挡主窗口交互，普通弹窗可随处关闭。";

		// 开关归弹窗控件自己：按钮只投递“请求打开”
		auto& w_pop = root.at<ui::Id("pop")>();
		w_pop.idname = "wg2pop";
		root.at<ui::Id("pop"), ui::Id("popText")>().text = "wg2 普通弹窗";

		auto& w_popBtn = root.at<ui::Id("buttons"), ui::Id("popBtn")>();
		w_popBtn.label = "打开普通弹窗";
		w_popBtn.onClick = [&w_pop] { w_pop.open = true; };

		auto& w_modal = root.at<ui::Id("modal")>();
		w_modal.idname = "wg2modal";
		root.at<ui::Id("modal"), ui::Id("modalText")>().text = "wg2 模态弹窗";

		auto& w_modalBtn = root.at<ui::Id("buttons"), ui::Id("modalBtn")>();
		w_modalBtn.label = "打开模态弹窗";
		w_modalBtn.onClick = [&w_modal] { w_modal.open = true; };

		auto& w_close = root.at<ui::Id("modal"), ui::Id("modalClose")>();
		w_close.label = "关闭";
		w_close.onClick = [] { Mk::wg2::closePopup(); };
	}
};

// p16 颜色编辑：ColorEdit3/4 + ColorPicker3/4（wg2）


namespace ui = Mk::wg2;   // 本文件用短名

// —— 拾取器区：两个拾取器并排，收在折叠容器里 ——
using PickerRow = ui::HBox<ui::Id("pickRow"),
	ui::ColorPicker3<ui::Id("pick3")>,
	ui::ColorPicker4<ui::Id("pick4")>>;

using PickerBox = ui::Collapsing<ui::Id("collapsing"), PickerRow>;

struct PageColor {
	static constexpr const char* title = "颜色编辑";
	static constexpr const char* desc  = "wg2 ColorEdit3/4 与 ColorPicker3/4：std::array<float,3|4>* 绑定；拾取器可包进折叠容器。";
	static constexpr std::string_view code = snips::kColor;

	// 根只列结构：两个编辑框 + 拾取器区
	using Root = ui::VBox<ui::Id("root"),
		ui::ColorEdit3<ui::Id("rgb")>,
		ui::ColorEdit4<ui::Id("rgba")>,
		PickerBox>;

	Root root;

	std::array<float, 3> col3{0.9f, 0.3f, 0.2f};
	std::array<float, 4> col4{0.2f, 0.6f, 0.9f, 1.0f};
	std::array<float, 3> pick3{0.4f, 0.6f, 0.8f};
	std::array<float, 4> pick4{0.8f, 0.6f, 0.4f, 1.0f};

	PageColor() {
		auto& w_rgb = root.at<ui::Id("rgb")>();
		w_rgb.name = "RGB";
		w_rgb.color = &col3;

		auto& w_rgba = root.at<ui::Id("rgba")>();
		w_rgba.name = "RGBA";
		w_rgba.color = &col4;

		auto& w_box = root.at<ui::Id("collapsing")>();
		w_box.title = "拾取器（默认展开）";
		w_box.defaultOpen = true;

		auto& w_pick3 = root.at<ui::Id("collapsing"), ui::Id("pickRow"), ui::Id("pick3")>();
		w_pick3.name = "Pick RGB";
		w_pick3.color = &pick3;

		auto& w_pick4 = root.at<ui::Id("collapsing"), ui::Id("pickRow"), ui::Id("pick4")>();
		w_pick4.name = "Pick RGBA";
		w_pick4.color = &pick4;
	}
};

// p17 装饰件：ui::Tooltip/ui::Colored/ui::Indent/ui::ItemWidth + setVisibleFn/setEnabled


namespace ui = Mk::wg2;   // 本文件用短名


struct PageDeco {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "装饰件";
	static constexpr const char* desc  = "wg2 Tooltip/Colored/Indent/ItemWidth 为编译期包装；显隐用 setVisibleFn，禁用用 setEnabled(false)。";
	static constexpr std::string_view code = snips::kDeco;

using Root = ui::VBox<
ui::Id("root"),
ui::Tooltip<ui::Id("tip"),
ui::Label<ui::Id("tipTarget")>
>,
ui::Colored<ui::Id("colored"),
ui::Label<ui::Id("coloredText")>
>,
ui::Indent<ui::Id("indent"),
ui::Label<ui::Id("indentText")>
>,
ui::ItemWidth<ui::Id("width"),
ui::DragF<ui::Id("drag")>
>,
ui::Label<ui::Id("whenText")>,
ui::Colored<ui::Id("styled"),
ui::Button<ui::Id("styledBtn")>
>,
ui::Button<ui::Id("disabled")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	float drag = 0.5f;
	bool mute = false;

PageDeco() {


root.at<ui::Id("tip"), ui::Id("tipTarget")>().text = "悬停看我（tooltip 演示）";
root.at<ui::Id("tip")>().text = "提示文本";
root.at<ui::Id("colored")>().color = Mk::wg2::Vec4(0.4f, 0.9f, 0.6f, 1.0f);
root.at<ui::Id("colored"), ui::Id("coloredText")>().text = "彩色文字（colored 包裹）";
root.at<ui::Id("indent")>().amount = 24.0f;
root.at<ui::Id("indent"), ui::Id("indentText")>().text = "缩进的文本";
root.at<ui::Id("width")>().width = 180.0f;
auto& w_drag = root.at<ui::Id("width"), ui::Id("drag")>();
w_drag.name = "限宽拖拽";
w_drag.value = &drag;
root.at<ui::Id("whenText")>().text = "setVisibleFn 控制的文本，返回 false 时不渲染不占位。";
root.at<ui::Id("styled")>().color = Mk::wg2::Vec4(0.4f, 0.7f, 1.0f, 1.0f);
root.at<ui::Id("styled"), ui::Id("styledBtn")>().label = "Styled 主题按钮";
auto& w_disabled = root.at<ui::Id("disabled")>();
w_disabled.label = "禁用按钮（state.enabled=false）";
Mk::wg2::setEnabled(w_disabled, false);

	Mk::wg2::setVisibleFn(root.at<ui::Id("whenText")>(), [&] { return !mute; });
}


};

// p18 主题自适应：全局 Theme 切换 + rescale（wg2）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageTheme {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "主题与自适应";
	static constexpr const char* desc  = "wg2 全局 Theme 切换与 rescale 重载字号；局部主题可用 Colored/样式作用域代替。";
	static constexpr std::string_view code = snips::kTheme;

using Root = ui::VBox<
ui::Id("root"),
ui::HBox<ui::Id("row"),
ui::Button<ui::Id("dark")>,
ui::Button<ui::Id("light")>,
ui::Button<ui::Id("accent")>
>,
ui::Label<ui::Id("scopeNote")>,
ui::VBox<ui::Id("compact"),
ui::Button<ui::Id("compact1")>,
ui::Button<ui::Id("compact2")>
>,
ui::Label<ui::Id("rescaleNote")>,
ui::Button<ui::Id("rescale")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	Theme theme = Theme::dark();

PageTheme() {


auto& w_dark = root.at<ui::Id("row"), ui::Id("dark")>();
w_dark.label = "Dark";
w_dark.onClick = [&] { Mk::mkui<Mk::window>::Events().emit(Mk::ThemeChanged{Theme::dark()}); };
auto& w_light = root.at<ui::Id("row"), ui::Id("light")>();
w_light.label = "Light";
w_light.onClick = [&] { Mk::mkui<Mk::window>::Events().emit(Mk::ThemeChanged{Theme::light()}); };
auto& w_accent = root.at<ui::Id("row"), ui::Id("accent")>();
w_accent.label = "Accent 红";
w_accent.onClick = [&] {
Mk::mkui<Mk::window>::Events().emit(Mk::ThemeChanged{Theme::dark().withAccent(Mk::wg2::Vec4(1.0f, 0.0f, 0.0f, 1.0f))});
};
root.at<ui::Id("scopeNote")>().text = "局部主题：wg2 当前使用 Colored 装饰件替代 Styled";
root.at<ui::Id("compact")>().spacing = 2.0f;
root.at<ui::Id("compact"), ui::Id("compact1")>().label = "紧凑按钮一";
root.at<ui::Id("compact"), ui::Id("compact2")>().label = "紧凑按钮二";
root.at<ui::Id("rescaleNote")>().text = "rescale(24)：切字号（1.92 按需栅格化）；布局/控件/行高/间距全等比";
	auto& w_rescale = root.at<ui::Id("rescale")>();
	w_rescale.label = "切换字号 18 / 24";
	w_rescale.onClick = [&] {
const float cur = Mk::wg2::metrics::fontSize();   // 框架度量
Mk::mkui<Mk::window>::RegistrationWindow().rescaleAll(cur >= 23.5f ? 18.0f : 24.0f);
};

}


};

// p19 多窗口：双顶层窗口各自的帧计数 + 显隐切换（事件）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageWindow {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "多窗口链接";
	static constexpr const char* desc  = "两个顶层窗口各自一个渲染上下文与帧循环；绑定 wg2 控件到同一批外部变量 = 实时链接。";
	static constexpr std::string_view code = snips::kMultiWindow;

	using Root = ui::VBox<
		ui::Id("root"),
		ui::LabelText<ui::Id("gal")>,
		ui::LabelText<ui::Id("ins")>,
		ui::Button<ui::Id("toggle")>,
		ui::TextWrapped<ui::Id("note")>
	>;

	Root root;

	// 构造参数存成成员：lambda 若用 [&] 捕获参数会悬垂（参数出构造即亡）
	Mk::window* win = nullptr;
	Mk::window* inspectorWin = nullptr;

	PageWindow(Mk::window* w = nullptr, Mk::window* ins = nullptr) : win(w), inspectorWin(ins) {
		

		auto& w_gal = root.at<ui::Id("gal")>();
		w_gal.name = "Gallery 帧";
		w_gal.valueFn = [this] { return std::to_string((win ? win->frameIndex() : 0ull)); };
		auto& w_ins = root.at<ui::Id("ins")>();
		w_ins.name = "Inspector 帧";
		w_ins.valueFn = [this] { return inspectorWin ? std::to_string(inspectorWin->frameIndex()) : std::string("-"); };
		auto& w_toggle = root.at<ui::Id("toggle")>();
		w_toggle.label = "显示/隐藏 Inspector";
		w_toggle.onClick = [] {
			Mk::mkui<Mk::window>::Events().emit(ToggleInspector{});
		};
		root.at<ui::Id("note")>().text = "Inspector 只隐藏；Gallery 关闭后跟随退出。";

	}
};

// p20 文件对话框：FileDialog（系统对话框异步封装，wg2 页面）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageFile {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "文件对话框";
	static constexpr const char* desc  = "FileDialog：系统 IFileOpenDialog 异步封装（worker 线程）；"
"帧循环每帧 poll() 取结果。对话框期间不冻结。";
	static constexpr std::string_view code = snips::kFile;

using Root = ui::VBox<
ui::Id("root"),
ui::Button<ui::Id("open")>,
ui::LabelText<ui::Id("size")>,
ui::EllipsisLabel<ui::Id("path")>,
ui::LabelText<ui::Id("binaryText")>,
		ui::LabelText<ui::Id("missingText")>
>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	Mk::window* win = nullptr;   // 由内容区注入
	FileDialog dlg;
	Mk::EventSubscription m_OpenFileSub;   // OpenFile 事件订阅句柄（析构自动退订）
	std::string filePath;
	std::uintmax_t fileSize = 0;
	bool fileBinary = false;
	bool fileMissing = false;

PageFile(Mk::window* win = nullptr) {


auto& w_open = root.at<ui::Id("open")>();
w_open.label = "选文件…";
w_open.onClick = [this] { openDialog(); };
auto& w_size = root.at<ui::Id("size")>();
w_size.name = "文件大小";
w_size.valueFn = [&] { return std::to_string(fileSize) + " bytes"; };
auto& w_path = root.at<ui::Id("path")>();
w_path.text = "(none)";
w_path.valueFn = [&] { return filePath.empty() ? std::string("(none)") : filePath; };
root.at<ui::Id("binaryText")>().name = "二进制";
auto& w_missingText = root.at<ui::Id("missingText")>();
w_missingText.name = "错误";
w_missingText.value = "文件不可读";
	Mk::wg2::setVisibleFn(root.at<ui::Id("binaryText")>(), [&] { return !filePath.empty() && fileBinary; });
	Mk::wg2::setVisibleFn(root.at<ui::Id("missingText")>(), [&] { return fileMissing; });

	// 对话框与结果都归本页；主菜单通过 OpenFile 事件通知本页
	auto& engine = Mk::mkui<Mk::window>::RegistrationWindow();
	m_OpenFileSub = engine.on<OpenFile>([this](const OpenFile&) { openDialog(); });
	if (win) win->watchFileDialog(dlg, [this](std::string path) { loadResult(std::move(path)); });

}


	// 依赖注入：默认构造后由内容区调用
	void attach(Mk::window* w) {
		win = w;
		if (win) {
			win->watchFileDialog(dlg, [this](std::string path) { loadResult(std::move(path)); });
			win->addShortcut(Mk::wg2::Key::O, [this] { openDialog(); }, true);   // Ctrl+O 归本页（对话框归本页）
		}
	}

	void openDialog() {
		dlg.open("Open File", {
			{"Text/Code", "*.txt;*.md;*.cpp;*.h;*.hpp;*.json;*.xml;*.ini;*.log"},
			{"All files", "*.*"},
		});
	}

	void loadResult(std::string path) {
		filePath = std::move(path);
		fileBinary = false;
		fileMissing = false;
		fileSize = 0;
		if (filePath.empty()) return;
		std::error_code ec;
		fileSize = std::filesystem::file_size(filePath, ec);
		std::ifstream in(filePath, std::ios::binary);
		if (!in) { fileMissing = true; return; }
		std::string head(1024, '\0');
		in.read(head.data(), static_cast<std::streamsize>(head.size()));
		fileBinary = head.find('\0') != std::string::npos;
	}
};

// p21 FnRender：裸 backend 绘制函数包装为 wg2 节点


namespace ui = Mk::wg2;   // 本文件用短名


// FnRender 页的裸绘制桥：自带演示值，不依赖任何外部状态
struct FnDrawerImpl {

	void operator()() const { Mk::wg2::backend::ProgressBar(0.42f, Mk::wg2::Vec2(-std::numeric_limits<float>::min(), 0.0f), "FnRender 演示条"); }
};

struct PageFnRender {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "FnRender 裸绘制";
	static constexpr const char* desc  = "wg2 FnWidget 包装裸 backend 绘制函数（F 类型默认构造，状态用指针捕获）。";
	static constexpr std::string_view code = snips::kFnRender;
using Root = ui::VBox<
ui::Id("root"),
FnWidget<ui::Id("fnView"), FnDrawerImpl>,
ui::Label<ui::Id("note")>
>;

	Root root;

PageFnRender() {


root.at<ui::Id("fnView")>().fn = FnDrawerImpl{};   // 自带演示值，不再依赖共享状态
root.at<ui::Id("note")>().text = "上方进度条用 backend 绘制函数画出，由 FnWidget 节点挂入 wg2 布局。";

}

};

// p22 wg2：新控件层演示页。PageHostWg2 保存渲染回调；wg2 layout 回调 在旧 demo
// ui::SubWindow 的 bounds 内执行 layout()。



namespace ui = Mk::wg2;   // 本文件用短名



struct PageWg2 {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "wg2：静态树 + 动态列表 opt-in";
	static constexpr const char* desc  = "普通控件是直接 struct：VBox<Id(\"...\"), ...> 编译期组合，"
			"字符串路径访问；只有 RuntimeList 内部才有 AnyWidget 类型擦除。";
	static constexpr std::string_view code = R"(using Root = VBox<
    Id("root"),
    Label<Id("title")>,
    SubWindow<Id("listwin"),
        RuntimeList<Id("list")>>
>;)";

	using Wg2Root = ui::VBox<
		ui::Id("root"),
		ui::Label<ui::Id("title")>,
		ui::HBox<ui::Id("row"),
			ui::Button<ui::Id("add")>,
			ui::LabelText<ui::Id("count")>
		>,
		ui::SubWindow<ui::Id("listwin"),
			ui::RuntimeList<ui::Id("list")>
		>
	>;

	Wg2Root root;

	// 本页自己的数据
	int clicks = 0;

	PageWg2() {
		

		root.at<ui::Id("title")>().text = "这是 Mk::wg2 静态树（PageDemo 演示槽内渲染）";
		root.at<ui::Id("row"), ui::Id("add")>().label = "添加 wg2 动态项";
		root.at<ui::Id("row"), ui::Id("count")>().name = "clicks";

		auto& w_listwin = root.at<ui::Id("listwin")>();
		w_listwin.height = 180.0f;
		w_listwin.idname = "wg2:list";

		root.at<ui::Id("row"), ui::Id("add")>().onClick = [&] {
			++clicks;
			auto label = std::make_unique<ui::Label<ui::Id("item")>>(
				"wg2 动态项 #" + std::to_string(clicks));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(label));
			any.idname = "wg2item" + std::to_string(clicks);
			root.at<ui::Id("listwin"), ui::Id("list")>().add(std::move(any));
		};

	}

};

// p23 wg2 控件巡礼：输入 / 显示 / 装饰件 / 页签 在同一棵静态树中。



namespace ui = Mk::wg2;   // 本文件用短名


struct PageWg2Catalog {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "wg2：控件巡礼";
	static constexpr const char* desc  = "输入、显示、装饰件、页签等控件全部是直接 struct，"
			"经 VBox/HBox/SubWindow 编译期组合，字符串路径访问。";
	static constexpr std::string_view code = R"(using Root = VBox<
    Id("root"),
    HBox<Id("row"),
        CheckBox<Id("check")>,
        SliderF<Id("volume")>
    >
>;)";

	using Root = ui::VBox<
		ui::Id("root"),
		ui::SeparatorText<ui::Id("input_head")>,
		ui::HBox<ui::Id("input_row"),
			ui::CheckBox<ui::Id("check")>,
			InputText<ui::Id("text"), 32>,
			ui::SliderF<ui::Id("volume")>
		>,
		ui::SeparatorText<ui::Id("display_head")>,
		ui::HBox<ui::Id("display_row"),
			ui::ProgressBar<ui::Id("bar")>,
			ui::LabelText<ui::Id("count")>
		>,
		ui::Colored<ui::Id("colored"),
			ui::Label<ui::Id("color_label")>
		>,
		ui::Tooltip<ui::Id("tip"),
			ui::Button<ui::Id("tip_btn")>
		>,
		ui::SubWindow<ui::Id("tabwin"),
			ui::TabBar<ui::Id("tabs"),
				ui::Tab<ui::Id("tab_a"),
					ui::Label<ui::Id("tab_a_text")>
				>,
				ui::Tab<ui::Id("tab_b"),
					ui::Label<ui::Id("tab_b_text")>
				>
			>
		>
	>;

	Root root;

	// 本页自己的数据（不共享、不依赖外部状态容器）
	int clicks = 0;

	float volume = 0.6f;
	bool checked = false;

	PageWg2Catalog() {
		

		root.at<ui::Id("input_head")>().name = "输入";
		auto& w_check = root.at<ui::Id("input_row"), ui::Id("check")>();
		w_check.name = "静音";
		w_check.checked = &checked;
		auto& w_text = root.at<ui::Id("input_row"), ui::Id("text")>();
		w_text.name = "文本";
		w_text.setName("hello wg2");
		auto& w_volume = root.at<ui::Id("input_row"), ui::Id("volume")>();
		w_volume.name = "音量";
		w_volume.value = &volume;

		root.at<ui::Id("display_head")>().name = "显示";
		root.at<ui::Id("display_row"), ui::Id("bar")>().fraction = &volume;
		root.at<ui::Id("display_row"), ui::Id("count")>().name = "clicks";

		root.at<ui::Id("colored")>().color = Mk::wg2::Vec4(0.4f, 0.9f, 0.6f, 1.0f);
		root.at<ui::Id("colored"), ui::Id("color_label")>().text = "Colored 装饰件";

		auto& w_tip_btn = root.at<ui::Id("tip"), ui::Id("tip_btn")>();
		w_tip_btn.label = "悬停看提示";
		w_tip_btn.onClick = [&] { ++clicks; };
		root.at<ui::Id("tip")>().text = "这是 Tooltip 装饰件";

		auto& w_tabwin = root.at<ui::Id("tabwin")>();
		w_tabwin.height = 170.0f;
		w_tabwin.idname = "wg2catalog:tabs";
		root.at<ui::Id("tabwin"), ui::Id("tabs"), ui::Id("tab_a")>().title = "页 A";
		root.at<ui::Id("tabwin"), ui::Id("tabs"), ui::Id("tab_a"), ui::Id("tab_a_text")>().text = "编译期 Tab A";
		root.at<ui::Id("tabwin"), ui::Id("tabs"), ui::Id("tab_b")>().title = "页 B";
		root.at<ui::Id("tabwin"), ui::Id("tabs"), ui::Id("tab_b"), ui::Id("tab_b_text")>().text = "编译期 Tab B";

	}

};

// p24 布局·基础：ui::VBox 堆叠 / ui::HBox 横排 / 间距与边距（简单静态）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageLayoutBasic {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "布局·基础：VBox 堆叠 / HBox 横排";
	static constexpr const char* desc  = "最简单的两种组合：VBox 按行堆叠、HBox 按列排布；"
			"子项间距由容器 spacing、整体边距由 marginX/marginY 控制。";
	static constexpr std::string_view code = snips::kLayoutBasic;

	using Root = ui::VBox<
		ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		ui::HBox<ui::Id("row1"),
			ui::Button<ui::Id("a1")>,
			ui::Button<ui::Id("a2")>,
			ui::Button<ui::Id("a3")>>,
		ui::HBox<ui::Id("row2"),
			ui::Button<ui::Id("b1")>,
			ui::Button<ui::Id("b2")>>,
		ui::VBox<ui::Id("stack"),
			ui::Label<ui::Id("s1")>,
			ui::Label<ui::Id("s2")>,
			ui::Label<ui::Id("s3")>>,
		ui::Label<ui::Id("note")>>;

	Root root;

	PageLayoutBasic() {
		

		root.at<ui::Id("intro")>().text = "HBox：三个按钮自动均分宽度（都可增长）";

		auto& row1 = root.at<ui::Id("row1")>();
		row1.at<ui::Id("a1")>().label = "左";
		row1.at<ui::Id("a2")>().label = "中";
		row1.at<ui::Id("a3")>().label = "右";

		auto& b1 = root.at<ui::Id("row2"), ui::Id("b1")>();
		b1.label = "固定 160";
		Mk::wg2::sizeOf(b1).fixedW = 160.0f;

		auto& b2 = root.at<ui::Id("row2"), ui::Id("b2")>();
		b2.label = "吃掉剩余宽度（stretch = 1）";
		Mk::wg2::setStretch(b2, 1.0f);

		auto& stack = root.at<ui::Id("stack")>();
		stack.at<ui::Id("s1")>().text = "VBox 第一行";
		stack.at<ui::Id("s2")>().text = "VBox 第二行";
		stack.at<ui::Id("s3")>().text = "VBox 第三行";
		root.at<ui::Id("note")>().text = "把窗口拖宽：HBox 跟着变宽，VBox 只吃高度。";

	}
};

// p25 布局·尺寸策略：fixed / pref / min / max / stretch / em（静态，随字号联动）


namespace ui = Mk::wg2;   // 本文件用短名


struct PageLayoutSize {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "布局·尺寸策略：fixed / pref / min / max / stretch / em";
	static constexpr const char* desc  = "state.size 覆盖控件尺寸：fixedW 钉死、prefW 期望值、stretch 分配剩余、"
			"prefWEm 按字号换算（字体缩放后宽度自动跟随）。";
	static constexpr std::string_view code = snips::kLayoutSize;

	using Root = ui::VBox<
		ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		ui::HBox<ui::Id("row1"),
			ui::Button<ui::Id("fixed")>,
			ui::Button<ui::Id("pref")>,
			ui::Button<ui::Id("stretch")>>,
		ui::HBox<ui::Id("row2"),
			ui::Button<ui::Id("em")>,
			ui::Label<ui::Id("fixedH")>,
			ui::Button<ui::Id("max")>>,
		ui::Label<ui::Id("note")>>;

	Root root;

	PageLayoutSize() {
		

		root.at<ui::Id("intro")>().text = "同一行三种策略：固定 170 / 期望 200 / 吃掉剩余";
		auto& w_fixed = root.at<ui::Id("row1"), ui::Id("fixed")>();
		w_fixed.label = "fixedW = 170";
		Mk::wg2::sizeOf(w_fixed).fixedW = 170.0f;
		auto& w_pref = root.at<ui::Id("row1"), ui::Id("pref")>();
		w_pref.label = "prefW = 200";
		Mk::wg2::sizeOf(w_pref).prefW = 200.0f;
		auto& w_stretch = root.at<ui::Id("row1"), ui::Id("stretch")>();
		w_stretch.label = "stretch = 1";
		Mk::wg2::setStretch(w_stretch, 1.0f);

		auto& w_em = root.at<ui::Id("row2"), ui::Id("em")>();
		w_em.label = "prefWEm = 9（跟字号）";
		Mk::wg2::sizeOf(w_em).prefWEm = 9.0f;
		auto& w_fixedH = root.at<ui::Id("row2"), ui::Id("fixedH")>();
		w_fixedH.text = "固定高 48";
		Mk::wg2::sizeOf(w_fixedH).fixedH = 48.0f;
		auto& w_max = root.at<ui::Id("row2"), ui::Id("max")>();
		w_max.label = "maxW = 120（可被压缩）";
		Mk::wg2::sizeOf(w_max).maxW = 120.0f;
		root.at<ui::Id("note")>().text = "在主题页切换字号 18/24，em 宽度会跟着变，像素值不变。";

	}
};

// p26 布局·复杂静态：Grid 网格 / Wrap 换行 / Overlay 叠放（嵌套组合）


namespace ui = Mk::wg2;   // 本文件用短名（与 gallery_app.h 的壳定义同风格）

// —— 三个演示区块各自命名 ——
using GridDemo = ui::Grid<ui::Id("grid"),
	ui::Button<ui::Id("g0")>, ui::Button<ui::Id("g1")>, ui::Button<ui::Id("g2")>,
	ui::Button<ui::Id("g3")>, ui::Button<ui::Id("g4")>, ui::Button<ui::Id("g5")>>;

using WrapDemo = ui::Wrap<ui::Id("wrap"),
	ui::Button<ui::Id("w0")>, ui::Button<ui::Id("w1")>, ui::Button<ui::Id("w2")>,
	ui::Button<ui::Id("w3")>, ui::Button<ui::Id("w4")>, ui::Button<ui::Id("w5")>>;

using OverlayDemo = ui::Overlay<ui::Id("ov"),
	ui::Label<ui::Id("ovBase")>,
	ui::Offset<ui::Id("ovOff"), ui::Button<ui::Id("ovBtn")>>>;

struct PageLayoutGrid {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "布局·复杂静态：Grid / Wrap / Overlay";
	static constexpr const char* desc  = "Grid 按列数铺网格、Wrap 放不下自动换行、Overlay 同区域叠放（配合 Offset 错位）。"
			"三者都可以再套 VBox/HBox 组成任意复杂结构。";
	static constexpr std::string_view code = snips::kLayoutGrid;

	// 根只列结构：标题 / 网格 / 换行 / 叠放 / 说明
	using Root = ui::VBox<ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		GridDemo,
		ui::Label<ui::Id("wrapTitle")>,
		WrapDemo,
		ui::Label<ui::Id("ovTitle")>,
		OverlayDemo,
		ui::Label<ui::Id("note")>>;

	Root root;

	PageLayoutGrid() {
		

		root.at<ui::Id("intro")>().text = "Grid：3 列 × 2 行，列宽均分";

		auto& w_grid = root.at<ui::Id("grid")>();
		w_grid.cols = 3;
		w_grid.spacing = 8.0f;
		for (int i = 0; i < 6; ++i) {
			const auto label = "格子 " + std::to_string(i);
			switch (i) {
			case 0: w_grid.at<ui::Id("g0")>().label = label; break;
			case 1: w_grid.at<ui::Id("g1")>().label = label; break;
			case 2: w_grid.at<ui::Id("g2")>().label = label; break;
			case 3: w_grid.at<ui::Id("g3")>().label = label; break;
			case 4: w_grid.at<ui::Id("g4")>().label = label; break;
			case 5: w_grid.at<ui::Id("g5")>().label = label; break;
			}
		}

		root.at<ui::Id("wrapTitle")>().text = "Wrap：宽度不够自动换行（拖窄窗口看效果）";
		auto& w_wrap = root.at<ui::Id("wrap")>();
		w_wrap.spacing = 8.0f;
		w_wrap.at<ui::Id("w0")>().label = "标签 A";
		w_wrap.at<ui::Id("w1")>().label = "标签 B";
		w_wrap.at<ui::Id("w2")>().label = "标签 C";
		w_wrap.at<ui::Id("w3")>().label = "标签 D";
		w_wrap.at<ui::Id("w4")>().label = "标签 E";
		w_wrap.at<ui::Id("w5")>().label = "标签 F";

		root.at<ui::Id("ovTitle")>().text = "Overlay：文字在底层，按钮用 Offset 浮在上面";
		root.at<ui::Id("ov"), ui::Id("ovBase")>().text = "底层文字（会被上面的按钮压住一部分）";
		auto& w_ovOff = root.at<ui::Id("ov"), ui::Id("ovOff")>();
		w_ovOff.dxEm = 9.0f;
		w_ovOff.dyEm = 0.2f;
		w_ovOff.child.label = "浮层按钮";

		root.at<ui::Id("note")>().text = "复杂布局 = 这些容器随意嵌套，路径 at<Id, Id, ...>() 依旧可直达。";

	}
};

// p27 布局·简单动态：RuntimeList 运行时增删（墓碑机制）


namespace ui = Mk::wg2;   // 本文件用短名

// —— 工具条 + 列表区 ——
using ListToolbar = ui::HBox<ui::Id("bar"),
	ui::Button<ui::Id("add")>,
	ui::Button<ui::Id("del")>,
	ui::LabelText<ui::Id("count")>>;

using ListZone = ui::SubWindow<ui::Id("zone"), ui::RuntimeList<ui::Id("list")>>;

struct PageLayoutRuntime {
	static constexpr const char* title = "布局·简单动态：RuntimeList 增删";
	static constexpr const char* desc  = "静态树里嵌一个 RuntimeList：运行时 add/remove 项不破坏兄弟节点，"
		"渲染回调内增删也安全（墓碑 + pending）。";
	static constexpr std::string_view code = snips::kLayoutRuntime;

	// 根只列结构：说明 / 工具条 / 列表区 / 注解
	using Root = ui::VBox<ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		ListToolbar,
		ListZone,
		ui::Label<ui::Id("note")>>;

	Root root;
	int added = 0;

	PageLayoutRuntime() {
		root.at<ui::Id("intro")>().text = "点击添加：新项进入下方滚动区；删除总是移除末项";

		auto& w_add = root.at<ui::Id("bar"), ui::Id("add")>();
		w_add.label = "添加一项";
		w_add.onClick = [this] {
			auto item = std::make_unique<ui::Label<ui::Id("item")>>(
				"列表项 #" + std::to_string(++added));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(item));
			any.idname = "item" + std::to_string(added);
			root.at<ui::Id("zone")>().child<0>().add(std::move(any));
		};

		auto& w_del = root.at<ui::Id("bar"), ui::Id("del")>();
		w_del.label = "删除末项";
		w_del.onClick = [this] { root.at<ui::Id("zone")>().child<0>().removeLast(); };

		auto& w_count = root.at<ui::Id("bar"), ui::Id("count")>();
		w_count.name = "当前项数";
		w_count.valueFn = [this] { return std::to_string(root.at<ui::Id("zone")>().child<0>().size()); };

		auto& w_zone = root.at<ui::Id("zone")>();
		w_zone.idname = "layoutRuntimeList";
		w_zone.height = 180.0f;
		w_zone.border = true;

		root.at<ui::Id("note")>().text = "项是 Label<Id(\"item\")> 的实例（同一类型、不同 idname），由 AnyWidget 统一持有。";
	}
};

// p28 布局·复杂动态：RuntimeGrid + RuntimeTabs 组合，随窗口伸缩


namespace ui = Mk::wg2;   // 本文件用短名（与 gallery_app.h 的壳定义同风格）

// —— 工具条 + 左右两块动态区 ——
using ToolBar = ui::HBox<ui::Id("bar"),
	ui::Button<ui::Id("addTile")>, ui::Button<ui::Id("addTab")>, ui::Button<ui::Id("clearTiles")>>;

using TileGrid = ui::SubWindow<ui::Id("gridZone"), ui::RuntimeGrid<ui::Id("grid")>>;
using TabPane  = ui::SubWindow<ui::Id("tabZone"),  ui::RuntimeTabs<ui::Id("tabs")>>;
using BodyRow  = ui::HBox<ui::Id("body"), TileGrid, TabPane>;

struct PageLayoutDynamic {
	// 页面元数据（Page 用它填外壳）
	static constexpr const char* title = "布局·复杂动态：RuntimeGrid + RuntimeTabs";
	static constexpr const char* desc  = "两个动态容器并排：左边网格随窗口宽度自动排布列，右边页签运行时追加；"
			"整体由 HBox 分配，SubWindow 给各自滚动。";
	static constexpr std::string_view code = snips::kLayoutDynamic;

	// 根只列结构：说明 / 工具条 / 两块动态区 / 注解
	using Root = ui::VBox<ui::Id("root"),
		ui::Label<ui::Id("intro")>,
		ToolBar,
		BodyRow,
		ui::Label<ui::Id("note")>>;

	Root root;
	int tiles = 0;
	int tabs = 0;

	PageLayoutDynamic() {
		

		root.at<ui::Id("intro")>().text = "左边网格加卡片、右边页签加页；窗口变窄时网格自动压列宽";

		auto& w_body = root.at<ui::Id("body")>();
		auto& w_grid = w_body.at<ui::Id("gridZone")>();
		auto& w_tabs = w_body.at<ui::Id("tabZone")>();

		auto& w_addTile = root.at<ui::Id("bar"), ui::Id("addTile")>();
		w_addTile.label = "网格 +1";
		w_addTile.onClick = [this, &w_grid] {
			auto tile = std::make_unique<ui::Label<ui::Id("tile")>>(
				"卡片 " + std::to_string(++tiles));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(tile));
			any.idname = "tile" + std::to_string(tiles);
			w_grid.child<0>().add(std::move(any));
		};

		auto& w_addTab = root.at<ui::Id("bar"), ui::Id("addTab")>();
		w_addTab.label = "页签 +1";
		w_addTab.onClick = [this, &w_tabs] {
			auto body = std::make_unique<ui::Label<ui::Id("tabBody")>>(
				"第 " + std::to_string(++tabs) + " 页的内容");
			ui::AnyWidget any = ui::AnyWidget::own(std::move(body));
			any.idname = "tab" + std::to_string(tabs);
			w_tabs.child<0>().add("页 " + std::to_string(tabs), std::move(any));
		};

		auto& w_clearTiles = root.at<ui::Id("bar"), ui::Id("clearTiles")>();
		w_clearTiles.label = "清空网格";
		w_clearTiles.onClick = [&w_grid] { w_grid.child<0>().clear(); };

		w_grid.idname = "layoutDynGrid";
		w_grid.height = 220.0f;
		w_grid.border = true;
		w_grid.child<0>().cols = 2;
		w_grid.child<0>().spacing = 8.0f;

		w_tabs.idname = "layoutDynTabs";
		w_tabs.height = 220.0f;
		w_tabs.border = true;

		root.at<ui::Id("note")>().text = "两个容器都是 wg2 的动态层（AnyWidget 类型擦除），静态树其余部分完全不受影响。";

		// 初始示例：一格一页，打开页面就能看到动态内容（也便于验证页签内容不压页签栏）
		tiles = 1;
		{
			auto tile0 = std::make_unique<ui::Label<ui::Id("tile")>>("卡片 1");
			ui::AnyWidget a0 = ui::AnyWidget::own(std::move(tile0));
			a0.idname = "tile1";
			w_grid.child<0>().add(std::move(a0));
		}
		tabs = 1;
		{
			auto body0 = std::make_unique<ui::Label<ui::Id("tabBody")>>("第 1 页的内容");
			ui::AnyWidget b0 = ui::AnyWidget::own(std::move(body0));
			b0.idname = "tab1";
			w_tabs.child<0>().add("页 1", std::move(b0));
		}

	}
};
} // namespace gallery
