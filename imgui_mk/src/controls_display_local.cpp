module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;
import :controls_display;

// controls_display 分区的原生补齐实现。
//
// 后端接口分区没有「在绘制列表上贴图」的入口（backend::Image 走的是原生 item 语义，
// 会提交 item 并推进光标，与 Image 控件旧的直接绘制行为不同）；这里只补一个最小的
// 列表级贴图操作，供 Image 控件保持原有绘制行为。

namespace Mk::wg2::detail {

void displayDrawImage(backend::NativeDrawList list, TextureHandle texture, Vec2 a, Vec2 b,
	Vec2 uv0, Vec2 uv1, Color32 tint, float rounding) {
	ImDrawList* dl = static_cast<ImDrawList*>(list);
	if (!dl) return;
	const ImVec2 pMin(a.x, a.y);
	const ImVec2 pMax(b.x, b.y);
	const ImVec2 uvMin(uv0.x, uv0.y);
	const ImVec2 uvMax(uv1.x, uv1.y);
	const ImU32 col = static_cast<ImU32>(tint);
	// 1.92 起 AddImage/AddImageRounded 接收 ImTextureRef（ImTextureID 可隐式转换）
	const ImTextureRef texRef(static_cast<ImTextureID>(texture.id));
	if (rounding > 0.0f) {
		dl->AddImageRounded(texRef, pMin, pMax, uvMin, uvMax, col, rounding);
	}
	else {
		dl->AddImage(texRef, pMin, pMax, uvMin, uvMax, col);
	}
}

} // namespace Mk::wg2::detail
