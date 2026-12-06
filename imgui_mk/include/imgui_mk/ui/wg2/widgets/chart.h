#pragma once
// Mk::wg2 图表：折线 / 柱状（draw list 自绘，无第三方依赖）
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>

namespace Mk::wg2 {

namespace detail {
// 数值 → 像素（y 轴翻转，超出范围钳制；lo==hi 落在中间）
inline float mapValue(float v, float lo, float hi, float yBottom, float yTop) {
	if (hi <= lo) return (yBottom + yTop) * 0.5f;
	const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
	return yBottom + (yTop - yBottom) * t;
}
} // namespace detail

struct ChartSeries {
	std::vector<float> values;
	ImU32 color = 0;          // 0 = 主题 PlotLines 色
	std::string name;
};

template<FixedString Id>
struct LineChart {
	static constexpr auto id = Id;

	std::vector<ChartSeries> series;
	bool grid = true;
	std::string idname;
	std::vector<ImVec2> lineVertices;   // 折线顶点复用缓冲：避免每帧分配

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 320.0f, avail.h > 0.0f ? avail.h : 160.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (r.w <= 16.0f || r.h <= 16.0f) return;
		ImGui::SetCursorPos(ImVec2(r.x, r.y));
		const ImVec2 o = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 a(o.x + 36.0f, o.y + 8.0f);
		const ImVec2 b(o.x + r.w - 8.0f, o.y + r.h - 8.0f);

		float lo = 0.0f;
		float hi = 1.0f;
		bool any = false;
		for (const auto& s : series) {
			for (float v : s.values) {
				if (!any) { lo = hi = v; any = true; }
				else { lo = std::min(lo, v); hi = std::max(hi, v); }
			}
		}
		if (!any) { lo = 0.0f; hi = 1.0f; }
		if (hi <= lo) hi = lo + 1.0f;

		if (grid) {
			const ImU32 g = ImGui::GetColorU32(ImGuiCol_Separator);
			for (int i = 0; i <= 4; ++i) {
				const float y = a.y + (b.y - a.y) * static_cast<float>(i) / 4.0f;
				dl->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), g);
			}
		}
		const ImU32 axis = ImGui::GetColorU32(ImGuiCol_TextDisabled);
		dl->AddLine(ImVec2(a.x, a.y), ImVec2(a.x, b.y), axis);
		dl->AddLine(ImVec2(a.x, b.y), ImVec2(b.x, b.y), axis);

		for (const auto& s : series) {
			if (s.values.size() < 2) continue;
			const ImU32 col = s.color ? s.color : ImGui::GetColorU32(ImGuiCol_PlotLines);
			// 一条折线一次提交（旧实现每两点一次 AddLine）；大点集按像素列降采样，只保留每列 min/max 峰值
			buildPolyline(s, a, b, lo, hi);
			if (lineVertices.size() >= 2) {
				dl->AddPolyline(lineVertices.data(), static_cast<int>(lineVertices.size()), col, 1.5f);   // 1.92：AddPolyline 参数序改为 (col, thickness, flags)
			}
		}

		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.2f", hi);
		dl->AddText(ImVec2(o.x + 2.0f, a.y - 6.0f), axis, buf);
		std::snprintf(buf, sizeof(buf), "%.2f", lo);
		dl->AddText(ImVec2(o.x + 2.0f, b.y - 6.0f), axis, buf);
	}

	// 折线顶点：小点集逐点原样（与旧实现几何等价），大点集按像素列降采样（每列保留 min/max）
	void buildPolyline(const ChartSeries& s, const ImVec2& a, const ImVec2& b, float lo, float hi) {
		lineVertices.clear();
		const int count = static_cast<int>(s.values.size());
		const float spanX = b.x - a.x;
		const float denom = static_cast<float>(count - 1);
		auto point = [&](int i) {
			return ImVec2(a.x + spanX * static_cast<float>(i) / denom,
				detail::mapValue(s.values[static_cast<std::size_t>(i)], lo, hi, b.y, a.y));
		};
		const int columns = static_cast<int>(spanX);
		if (columns <= 0 || count <= columns * 2) {   // 每像素列不足 2 点：直接逐点连线
			lineVertices.reserve(static_cast<std::size_t>(count));
			for (int i = 0; i < count; ++i) lineVertices.push_back(point(i));
			return;
		}
		lineVertices.reserve(static_cast<std::size_t>(columns) * 2 + 2);
		lineVertices.push_back(point(0));
		for (int c = 0; c < columns; ++c) {
			const int begin = static_cast<int>(static_cast<long long>(c) * count / columns);
			const int end = static_cast<int>(static_cast<long long>(c + 1) * count / columns);
			if (begin >= end) continue;
			int iMin = begin, iMax = begin;
			for (int i = begin + 1; i < end; ++i) {
				const float v = s.values[static_cast<std::size_t>(i)];
				if (v < s.values[static_cast<std::size_t>(iMin)]) iMin = i;
				if (v > s.values[static_cast<std::size_t>(iMax)]) iMax = i;
			}
			// x 必须单调不减：同一列里按下标顺序输出 min/max
			if (iMin == iMax) {
				lineVertices.push_back(point(iMin));
			} else if (iMin < iMax) {
				lineVertices.push_back(point(iMin));
				lineVertices.push_back(point(iMax));
			} else {
				lineVertices.push_back(point(iMax));
				lineVertices.push_back(point(iMin));
			}
		}
		lineVertices.push_back(point(count - 1));
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct BarChart {
	static constexpr auto id = Id;

	std::vector<float> values;
	ImU32 color = 0;   // 0 = 主题 PlotHistogram 色
	float gap = 2.0f;
	std::string idname;

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 320.0f, avail.h > 0.0f ? avail.h : 140.0f};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (r.w <= 16.0f || r.h <= 16.0f || values.empty()) return;
		ImGui::SetCursorPos(ImVec2(r.x, r.y));
		const ImVec2 o = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 a(o.x + 36.0f, o.y + 8.0f);
		const ImVec2 b(o.x + r.w - 8.0f, o.y + r.h - 8.0f);

		float lo = 0.0f;
		float hi = 0.0f;
		for (float v : values) { lo = std::min(lo, v); hi = std::max(hi, v); }
		if (hi <= lo) hi = lo + 1.0f;

		const ImU32 col = color ? color : ImGui::GetColorU32(ImGuiCol_PlotHistogram);
		const float step = (b.x - a.x) / static_cast<float>(values.size());
		const float barW = std::max(1.0f, step - gap);
		const float zeroY = detail::mapValue(0.0f, lo, hi, b.y, a.y);
		for (std::size_t i = 0; i < values.size(); ++i) {
			const float x = a.x + step * static_cast<float>(i);
			const float y = detail::mapValue(values[i], lo, hi, b.y, a.y);
			const float top = std::min(y, zeroY);
			const float bottom = std::max(y, zeroY);
			dl->AddRectFilled(ImVec2(x, top), ImVec2(x + barW, bottom), col);
		}
		dl->AddLine(ImVec2(a.x, zeroY), ImVec2(b.x, zeroY), ImGui::GetColorU32(ImGuiCol_TextDisabled));
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
