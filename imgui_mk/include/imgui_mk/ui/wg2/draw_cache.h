#pragma once
// 控件几何缓存（方案 B）：录制一个控件的 ImDrawList 输出，内容与布局都不变时直接回放，
// 跳过该控件的排版与顶点生成。
//
// 只依赖 imgui.h 的公共 API：PrimReserve / PrimWriteVtx / PrimWriteIdx / _VtxCurrentIdx
// 都是公开成员；唯一需要 imgui_internal.h 的是「提交一个只有矩形和 ID 的 item」——
// 否则跳过 draw() 后 ImGui 不知道这里有控件，hover / 点击 / 工具提示全部失效。
// 该桥接函数放在 src/imgui_mk.cpp（库内部），公共头不暴露 imgui_internal.h。
#include <imgui.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace Mk::wg2 {

// 一个控件的绘制输出快照。顶点是屏幕坐标，回放时按新原点平移。
struct CachedGeometry {
	std::vector<ImDrawVert> vtx;
	std::vector<ImDrawIdx> idx;
	// 录制时所在命令的纹理引用：1.92 起字体图集是 ImTextureData，
	// 直接存引用（后端在提交时解析 TexID）——记录时不能调 GetTexID()（图集还没上传会断言）。
	ImTextureRef texture{};
	std::uint64_t texStamp = 0;   // 图集纹理戳（尺寸/占用区变化 = 重新打包，UV 失效 → 整条作废）
	ImVec2 origin{};      // 录制时的屏幕原点
	ImVec2 size{};        // 控件尺寸（尺寸变化 = 文本可能重排，必须重录）
	std::uint64_t sig = 0;   // 内容签名（文案 / 颜色 / 可用宽度等）
	std::uint64_t gen = 0;   // 全局失效代数（主题 / 字体重建 / 样式覆盖变化）
	bool valid = false;

	void clear() {
		vtx.clear();
		idx.clear();
		valid = false;
	}
};

namespace detail {

// 诊断开关：MKUI_CACHE_DEBUG=1 打印回放/重录与不变量检查
inline bool geometryCacheDebug() {
	static const bool on = std::getenv("MKUI_CACHE_DEBUG") != nullptr;
	return on;
}

// 诊断计数（测试/统计用）：回放次数与重录次数
inline std::uint64_t& cacheHits() { static std::uint64_t n = 0; return n; }
inline std::uint64_t& cacheMisses() { static std::uint64_t n = 0; return n; }

// 字体图集纹理戳：宽高或占用区变化意味着图集重新打包（UV 全部变化），缓存必须作废。
// ImGui 1.92 动态图集会在加载新字形时增长/重排，这条规则替代了旧版的"重建即换代"。
inline std::uint64_t atlasTexStamp() {
	ImFontAtlas* atlas = ImGui::GetIO().Fonts;
	ImTextureData* tex = atlas ? atlas->TexData : nullptr;
	if (!tex) return 0;
	std::uint64_t h = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(tex));
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->Width);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->Height);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->UsedRect.w);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->UsedRect.h);
	return h;
}

// 提交只有矩形与 ID 的 item：让 hover / itemStateOf / 工具提示与正常绘制一致。
// 实现在 src/imgui_mk.cpp（内部包含 imgui_internal.h）。
bool submitCachedItem(const float rect[4], unsigned long long id);

// 光标边界兜底：SetCursorPos 之后本控件没有提交 item 时（纯自绘控件），把父窗口内容边界
// 推进到当前光标位置——复刻 1.91 的 legacy 行为。ImGui 1.92 起该隐式行为被移除，
// 窗口结束时会断言「用 SetCursorPos 扩边界」，纯绘制的控件必须先补这一步。
// 实现在 src/imgui_mk.cpp（内部包含 imgui_internal.h）。
void settleCursorBounds();

// 回放：把缓存顶点按 delta 平移后追加到当前 draw list，索引按新基址重定基。
// 纹理用录制时的纹理压栈（同一纹理时不会新建命令，等价于正常绘制的合并行为）。
inline void replayCachedGeometry(const CachedGeometry& g, ImVec2 delta) {
	if (!g.valid || g.vtx.empty() || g.idx.empty()) return;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	if (dl->CmdBuffer.Size <= 0) return;
	const int idxCount = static_cast<int>(g.idx.size());
	const int vtxCount = static_cast<int>(g.vtx.size());
	dl->PushTexture(g.texture);   // 1.92：PushTextureID 更名 PushTexture（收 ImTextureRef）
	// 基址在 PrimReserve 之前取：PrimWriteVtx 会逐顶点推进 _VtxCurrentIdx，
	// 索引写的是「相对本控件首顶点」的偏移 + 当前基址。
	const unsigned int base = dl->_VtxCurrentIdx;
	if (geometryCacheDebug() && dl->_VtxCurrentIdx != static_cast<unsigned int>(dl->VtxBuffer.Size)) {
		std::printf("[cache] !! invariant broken BEFORE replay: _VtxCurrentIdx=%u VtxSize=%d cmdVtxOffset=%u\n",
			dl->_VtxCurrentIdx, dl->VtxBuffer.Size, dl->_CmdHeader.VtxOffset);
		std::fflush(stdout);
	}
	dl->PrimReserve(idxCount, vtxCount);
	for (const ImDrawVert& v : g.vtx) {
		dl->PrimWriteVtx(ImVec2(v.pos.x + delta.x, v.pos.y + delta.y), v.uv, v.col);
	}
	for (const ImDrawIdx& i : g.idx) {
		dl->PrimWriteIdx(static_cast<ImDrawIdx>(i + base));
	}
	// 注意：PrimWriteVtx 内部已经做了 _VtxCurrentIdx++（见 imgui.h 的 ImDrawList::PrimWriteVtx），
	// 这里绝对不能再手动前移，否则每回放一次索引基址就漂移一次，后续控件全部画错。
	dl->PopTexture();
}

} // namespace detail
} // namespace Mk::wg2
