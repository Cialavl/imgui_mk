module;
#include <imgui.h>
#include <imgui_internal.h>

module mkui;
import std;
import :backend;

// 窗口叠放层使用的共享 item 标志与 hover 隔离：
//   AllowOverlap：允许后继（更上层）控件重叠并优先获得指针操作；
//   Disabled    ：只抑制交互、不改变外观；
//   hover 隔离  ：绘制指针穿透的装饰层时，绘制期间的 item 提交通常会改写
//                 g.HoveredId/HoveredIdIsDisabled；这里保存并在绘制后恢复，
//                 使下层交互控件继续保有自己的悬停/激活状态。
// 这些状态在 public header 中没有名字，所以集中在这个实现单元里。

namespace Mk::wg2::backend {

namespace {
struct SavedHover {
	ImGuiContext* context;
	ImGuiID hovered = 0;
	bool allowOverlap = false;
	bool disabled = false;
};

std::vector<SavedHover>& hoverStack() {
	static thread_local std::vector<SavedHover> stack;
	return stack;
}
} // namespace

void PushItemFlagAllowOverlap() { ImGui::PushItemFlag(ImGuiItemFlags_AllowOverlap, true); }
void PushItemFlagDisabled() { ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true); }
void PopItemFlag() { ImGui::PopItemFlag(); }

void BeginHoverIsolation() {
	ImGuiContext& g = *GImGui;
	hoverStack().push_back(SavedHover{&g, g.HoveredId, g.HoveredIdAllowOverlap, g.HoveredIdIsDisabled});
}

void EndHoverIsolation() {
	auto& stack = hoverStack();
	auto it = std::find_if(stack.rbegin(), stack.rend(), [](auto& item) { return item.context == GImGui; });
	if (it == stack.rend()) return;
	const SavedHover saved = *it;
	stack.erase(std::next(it).base());
	ImGuiContext& g = *GImGui;
	g.HoveredId = saved.hovered;
	g.HoveredIdAllowOverlap = saved.allowOverlap;
	g.HoveredIdIsDisabled = saved.disabled;
}

} // namespace Mk::wg2::backend
