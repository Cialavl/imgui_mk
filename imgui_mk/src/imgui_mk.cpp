// 库内部实现：只有这个文件接触 imgui_internal.h。
// 几何缓存回放时需要用 ImGui::ItemAdd 提交「只有矩形与 ID」的 item，
// 让 hover / 点击 / itemStateOf / 工具提示与正常绘制完全一致。
// 公共头（draw_cache.h）不包含 imgui_internal.h，使用者无感知。
#include <imgui.h>
#include <imgui_internal.h>

#include <imgui_mk/ui/wg2/draw_cache.h>

namespace Mk::wg2::detail {

bool submitCachedItem(const float rect[4], unsigned long long id) {
	if (ImGui::GetCurrentContext() == nullptr) return false;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	if (window == nullptr || window->SkipItems) return false;
	const ImRect bb(ImVec2(rect[0], rect[1]), ImVec2(rect[0] + rect[2], rect[1] + rect[3]));
	// 跳过 draw() 后必须自己维护「内容尺寸」：正常控件是靠 draw() 里的 ItemSize 撑开
	// window->DC.CursorMaxPos，子窗口的滚动范围（ContentSize）由此而来。不补的话
	// ContentSize 会缩水，ImGui 每帧把 Scroll 夹回去 —— 表现为「滚下去又弹回顶部」。
	ImGui::ItemSize(bb);
	return ImGui::ItemAdd(bb, static_cast<ImGuiID>(id));
}

// ImGui 1.92 起 SetCursorPos() 不再隐式扩展父边界，窗口结束时会断言「用 SetCursorPos 扩边界」。
// wg2 按矩形绝对定位控件：纯自绘控件（装饰/画布/自定义 draw）不会提交 item，边界就停在
// 光标处。这里补回 1.91 的 legacy 语义（边界推进到当前光标），父/子窗口内容尺寸保持原行为。
void settleCursorBounds() {
	if (ImGui::GetCurrentContext() == nullptr) return;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	if (window == nullptr || window->SkipItems) return;
	if (!window->DC.IsSetPos) return;
	window->DC.CursorMaxPos = ImMax(window->DC.CursorMaxPos, window->DC.CursorPos);
	window->DC.IsSetPos = false;
}

} // namespace Mk::wg2::detail
