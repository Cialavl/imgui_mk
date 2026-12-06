#pragma once
// p12 标签页：ui::TabBar/ui::Tab —— 按钮页签条 + 可见内容区（不走 ImGui 原生页签栏）
#include "../../demo_page.h"

namespace gallery {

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

} // namespace gallery
