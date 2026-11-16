#pragma once
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/font.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/static_layout.h>
#include <imgui_mk/ui/wg2/dynamic.h>
#include <imgui_mk/ui/wg2/basic_widgets.h>
#include <imgui_mk/ui/wg2/widgets/input.h>
#include <imgui_mk/ui/wg2/widgets/display.h>
#include <imgui_mk/ui/wg2/widgets/decorator.h>
#include <imgui_mk/ui/wg2/widgets/container.h>
#include <imgui_mk/ui/wg2/widgets/nav.h>
#include <imgui_mk/ui/wg2/widgets/composite.h>
#include <imgui_mk/ui/wg2/widgets/color.h>
#include <imgui_mk/ui/wg2/widgets/file.h>
#include <imgui_mk/ui/wg2/widgets/dataview.h>
#include <imgui_mk/ui/wg2/widgets/dragdrop.h>
#include <imgui_mk/ui/wg2/widgets/dialogs.h>
#include <imgui_mk/ui/wg2/widgets/selection.h>
#include <imgui_mk/ui/wg2/widgets/search.h>
#include <imgui_mk/ui/wg2/widgets/icon.h>
#include <imgui_mk/ui/wg2/widgets/contextmenu.h>
#include <imgui_mk/ui/wg2/widgets/chart.h>
#include <imgui_mk/ui/wg2/widgets/richtext.h>
#include <imgui_mk/ui/wg2/widgets/dock.h>
#include <imgui_mk/ui/wg2/widgets/scopes.h>
#include <imgui_mk/ui/wg2/i18n.h>
#include <imgui_mk/ui/wg2/motion.h>
#include <imgui_mk/ui/wg2/canvas.h>   // 画布/度量/交互补充层

// Mk::wg2 —— 纯编译期静态控件体系。
//
// 使用：
//   using namespace Mk::wg2;
//   using Root = VBox<
//       Id("root"),
//       HBox<Id("bar"), Button<Id("ok")>, Button<Id("cancel")>>,
//       RuntimeList<Id("list")>                            // 动态能力按需引入
//   >;
//
//   Root root;
//   root.at<Id("bar"), Id("ok")>().label = "OK";
//   layout(root, Rect{20, 20, 800, 600});
