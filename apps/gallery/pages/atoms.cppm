module mkui_gallery:pages_atoms;
import std;
import mkui;
import :snippets;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto textLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("label"_id, "文本原子（wg2 显示文本统一 text 字段）"), textColored("colored"_id),
		textWrapped("wrapped"_id), bulletText("bullet1"_id),
		bulletText("bullet2"_id), labelText("pair"_id),
		ellipsisLabel("ellipsis"_id), separatorText("section"_id));
}

struct PageText {
	static constexpr const char* title = "文本显示";
	static constexpr const char* desc = "wg2 显示控件直接使用 Label/TextColored/TextWrapped/BulletText/"
										"LabelText/EllipsisLabel/SeparatorText。";
	static constexpr std::string_view code = snips::kTexts;

	decltype(Mk::ui::part(textLayout())) root{textLayout()};

	void configure(Mk::WindowCore&) {

		auto& w_colored = root["colored"_id];
		w_colored.text = "彩色文本（TextColored）";
		w_colored.color = ui::Vec4(1.0f, 0.8f, 0.2f, 1.0f);
		root["wrapped"_id].text =
			"自动换行的长文本：wg2 原子控件语义与原生控件一致，数据+函数在控件内部。";
		root["bullet1"_id].text = "圆点项一";
		root["bullet2"_id].text = "圆点项二";
		auto& w_pair = root["pair"_id];
		w_pair.name = "属性";
		w_pair.value = "值";
		root["ellipsis"_id].text = "EllipsisLabel：路径/长文本自动截断加省略号（侧栏/路径等窄空间专用）";
		root["section"_id].name = "分隔标题";
	}
};

inline auto buttonLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		button("plain"_id, "普通按钮"), button("count"_id, "计数按钮"),
		labelText("buttonClicks"_id), imageButton("imgbtn"_id),
		labelText("clicks"_id),
		row("imageRow"_id).children(image("imageA"_id), image("imageB"_id)));
}

struct PageButton {
	static constexpr const char* title = "按钮与图片";
	static constexpr const char* desc =
		"wg2 Button（onClick）/ ImageButton / Image（不设纹理时用引擎默认棋盘）。";
	static constexpr std::string_view code = snips::kButton;

	decltype(Mk::ui::part(buttonLayout())) root{buttonLayout()};

	int clicks = 0;
	int imgBtnClicks = 0;

	void configure(Mk::WindowCore&) {

		auto& w_plain = root["plain"_id];
		w_plain.onClick = [this] { ++clicks; };
		auto& w_count = root["count"_id];
		w_count.onClick = [this] { clicks += 10; };
		auto& counter = root["buttonClicks"_id];
		counter.name = "按钮计数";
		counter.valueFn = [this] { return std::to_string(clicks); };
		auto& w_imgbtn = root["imgbtn"_id];
		w_imgbtn.size = ui::Vec2(96, 96); // 纹理留空 → 引擎默认棋盘
		w_imgbtn.onClick = [this] { ++imgBtnClicks; };
		auto& w_clicks = root["clicks"_id];
		w_clicks.name = "图片按钮点击";
		w_clicks.valueFn = [this] { return std::to_string(imgBtnClicks); };
	}
};

inline auto inputLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(inputText<128>("big"_id), labelText("echo"_id),
									  inputText<64>("small"_id));
}

struct PageInput {
	static constexpr const char* title = "文本输入";
	static constexpr const char* desc =
		"wg2 InputText<N>（N = 缓冲容量）编辑内部文本；name 作标签；setName 写入内容。";
	static constexpr std::string_view code = snips::kInputText;

	decltype(Mk::ui::part(inputLayout())) root{inputLayout()};

	void configure(Mk::WindowCore&) {

		auto& w_big = root["big"_id];
		w_big.name = "文本（128 字符）";
		w_big.setName("hello");
		auto& w_echo = root["echo"_id];
		w_echo.name = "内容回显";
		w_echo.valueFn = [this] { return root["big"_id].c_str(); };
		root["small"_id].name = "短文本输入（64 字符）";
	}
};

inline auto numberLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(inputInt("i"_id), inputFloat("f"_id),
									  inputDouble("d"_id), inputInt2("iv2"_id),
									  inputFloat2("fv2"_id));
}

struct PageNumber {
	static constexpr const char* title = "数值输入";
	static constexpr const char* desc =
		"wg2 InputInt/Float/Double 与 vec2 变体（std::array<T,2>* 绑定）。数值直接写回外部变量。";
	static constexpr std::string_view code = snips::kInputNum;

	decltype(Mk::ui::part(numberLayout())) root{numberLayout()};

	int iVal = 42;
	float fVal = 3.14f;
	double dVal = 2.718;
	std::array<int, 2> iv{10, 20};
	std::array<float, 2> fv{1.5f, 2.5f};

	void configure(Mk::WindowCore&) {

		root["i"_id].name = "整数";
		root["i"_id].value = &iVal;
		root["f"_id].name = "浮点";
		root["f"_id].value = &fVal;
		root["d"_id].name = "双精度";
		root["d"_id].value = &dVal;
		root["iv2"_id].name = "ivec2";
		root["iv2"_id].value = &iv;
		root["fv2"_id].name = "vec2";
		root["fv2"_id].value = &fv;
	}
};

inline auto dragLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(dragF("dragF"_id), dragI("dragI"_id),
									  sliderF("slideF"_id), sliderInt("slideI"_id),
									  sliderAngle("slideA"_id));
}

struct PageDrag {
	static constexpr const char* title = "拖拽与滑块";
	static constexpr const char* desc = "wg2 DragF/DragI（speed/mn/mx）与 "
										"SliderF/SliderInt/SliderAngle（角度转弧度）。值直接写回外部变量。";
	static constexpr std::string_view code = snips::kDrag;

	decltype(Mk::ui::part(dragLayout())) root{dragLayout()};

	float drag = 0.5f;
	int dragInt = 100;
	int slideI = 50;
	float angle = 0.785f;
	float volume = 0.6f;

	void configure(Mk::WindowCore&) {

		auto& w_dragF = root["dragF"_id];
		w_dragF.name = "拖拽f";
		root["dragF"_id].value = &drag;
		w_dragF.speed = 0.01f;
		root["dragI"_id].name = "拖拽i";
		root["dragI"_id].value = &dragInt;
		root["slideF"_id].name = "滑块f";
		root["slideF"_id].value = &volume;
		root["slideI"_id].name = "滑块i";
		root["slideI"_id].value = &slideI;
		root["slideA"_id].name = "角度";
		root["slideA"_id].valueRad = &angle;
	}
};

inline auto selectLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(checkBox("check"_id), radioButton("radio"_id),
									  radioGroup("group"_id), combo("combo"_id),
									  listBox("list"_id), selectable("row"_id),
									  checkboxFlags("bit1"_id),
									  checkboxFlags("bit2"_id),
									  checkboxFlags("bit3"_id), labelText("bits"_id));
}

struct PageSelect {
	static constexpr const char* title = "选择控件";
	static constexpr const char* desc =
		"wg2 CheckBox/RadioButton/RadioGroup/Combo/ListBox/Selectable/CheckboxFlags。"
		"items 数组需长寿命（static constexpr）。";
	static constexpr std::string_view code = snips::kSelect;

	decltype(Mk::ui::part(selectLayout())) root{selectLayout()};

	static constexpr const char* kItems[] = {"Option A", "Option B", "Option C"};

	bool mute = false;
	bool radioBool = false;
	int radio = 1, comboSel = 0, listSel = 0;
	bool rowSel = false;
	int bitFlags = 0b101;

	void configure(Mk::WindowCore&) {

		auto& w_check = root["check"_id];
		w_check.name = "勾选";
		w_check.checked = &mute;
		auto& w_radio = root["radio"_id];
		w_radio.name = "单选（布尔）";
		w_radio.active = &radioBool;
		auto& w_group = root["group"_id];
		w_group.items = kItems;
		w_group.count = 3;
		w_group.current = &radio;
		auto& w_combo = root["combo"_id];
		w_combo.name = "下拉";
		w_combo.current = &comboSel;
		w_combo.items = kItems;
		w_combo.count = 3;
		auto& w_list = root["list"_id];
		w_list.name = "列表";
		w_list.current = &listSel;
		w_list.items = kItems;
		w_list.count = 3;
		auto& w_row = root["row"_id];
		w_row.name = "可选中行";
		w_row.selected = &rowSel;
		root["bit1"_id].name = "位A";
		root["bit1"_id].flags = &bitFlags;
		root["bit1"_id].mask = 1;
		root["bit2"_id].name = "位B";
		root["bit2"_id].flags = &bitFlags;
		root["bit2"_id].mask = 2;
		root["bit3"_id].name = "位C";
		root["bit3"_id].flags = &bitFlags;
		root["bit3"_id].mask = 4;
		root["bits"_id].name = "位标志";

		root["bits"_id].valueFn = [this] { return "0b" + std::bitset<3>(bitFlags).to_string(); };
	}
};

inline auto feedbackLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(progressBar("bar1"_id), progressBar("bar2"_id),
									  plotLines("plot"_id), separator("sep"_id),
									  separatorText("section"_id));
}

struct PageFeedback {
	static constexpr const char* title = "反馈与指示";
	static constexpr const char* desc =
		"wg2 ProgressBar（fraction 绑定）/ PlotLines（外部 vector 只读绑定）/ Separator(Text)。";
	static constexpr std::string_view code = snips::kFeedback;

	decltype(Mk::ui::part(feedbackLayout())) root{feedbackLayout()};

	float volume = 0.6f;

	std::vector<float> samples = std::vector<float>(240);

	void configure(Mk::WindowCore&) {

		auto& w_bar1 = root["bar1"_id];
		w_bar1.fraction = &volume;
		w_bar1.overlay = "Loading";
		root["bar2"_id].fraction = &volume;
		root["plot"_id].name = "波形历史";
		// 曲线自己算：不依赖外部缓冲，也就不需要每帧填数据
		root["plot"_id].valuesFn = [this]() -> const std::vector<float>& {
			// 动画内容必须显式续帧：事件驱动渲染下没有输入就不会出帧，波形会停住。
			// 相位用真实时间（metrics::time()）而不是帧号：限帧/掉帧时波形速度依然稳定。
			ui::requestFrame();
			const float t = ui::metrics::time();
			for (std::size_t i = 0; i < samples.size(); ++i)
				samples[i] = 0.5f + 0.4f * std::sin((static_cast<float>(i) + t * 40.0f) * 0.08f);
			return samples;
		};
		root["section"_id].name = "分隔标题";
	}
};
} // namespace gallery
