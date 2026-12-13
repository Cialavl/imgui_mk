module;
#include "native_texture.h"

module mkui;

import std;
import :types;
import :backend;
import :controls_display;

// Image 由上层注册占位和交互状态，这里只绘制纹理。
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
	const auto texRef = mkui_native::resolve(texture.id);
	if (!texRef._TexData) return;
	if (rounding > 0.0f) {
		dl->AddImageRounded(texRef, pMin, pMax, uvMin, uvMax, col, rounding);
	}
	else {
		dl->AddImage(texRef, pMin, pMax, uvMin, uvMax, col);
	}
}

} // namespace Mk::wg2::detail
