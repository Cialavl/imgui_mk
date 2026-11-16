#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <tuple>
#include <vector>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/static_layout.h>

// Mk::wg2 复合控件补充：Tree / Menu / Popup / Table。

namespace Mk::wg2 {

// ============ Tree（可折叠节点） ============

template<FixedString Id, class... Children>
struct Tree {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string title;
	bool defaultOpen = false;
	ImGuiTreeNodeFlags flags = 0;
	// 上一帧是否展开：hint 据此感知开合（首帧取 defaultOpen，保证 hint/draw 顺序确定）
	mutable bool lastOpen = defaultOpen;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float h = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
		float w = ImGui::CalcTextSize(title.c_str()).x;
		if (lastOpen) {   // 收起时只占表头一行，不按内容占满
			std::apply([&](const auto&... c) {
				auto one = [&](const auto& child) {
					if (!widgetChrome(child).visible) return;
					const Size s = hintOf(child, avail);
					h += s.h;
					w = std::max(w, s.w);
				};
				(one(c), ...);
			}, children);
		}
		return Size{std::max(avail.w, w), h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const ImGuiTreeNodeFlags effective = flags | (defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
		lastOpen = ImGui::TreeNodeEx(title.empty() ? id.data : title.c_str(), effective);
		if (!lastOpen) return;

		float y = r.y + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, Size{r.w, r.h - (y - r.y)});
				drawWidget(child, Rect{r.x, y, s.w, s.h});
				y += s.h;
			};
			(one(c), ...);
		}, children);
		ImGui::TreePop();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ MenuItem / Menu ============

template<FixedString Id>
struct MenuItem {
	static constexpr auto id = Id;

	std::string name;
	std::string shortcut;
	bool selected = false;
	std::function<bool()> selectedFn;   // 拉取式勾选态（如"当前主题"菜单项）

	bool selectedNow() const { return selectedFn ? selectedFn() : selected; }
	std::function<void()> onClick;

	template<class F>
	void setOnClick(F&& cb) { onClick = std::forward<F>(cb); }

	Size hint(const Size&) const {
		return Size{ImGui::CalcTextSize(name.c_str()).x + 40.0f, ImGui::GetFrameHeight()};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (ImGui::MenuItem(name.c_str(), shortcut.empty() ? nullptr : shortcut.c_str(), selectedNow()) && onClick) {
			onClick();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct Menu {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string name;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!ImGui::BeginMenu(name.c_str())) return;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).visible) drawFlow(child);   // 弹菜单内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		ImGui::EndMenu();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct MenuBar {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	Size hint(const Size&) const {
		return Size{0.0f, ImGui::GetFrameHeight() + 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!ImGui::BeginMainMenuBar()) return;   // 浮顶独立菜单栏（宿主窗口无需 MenuBar 标志）
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).visible) drawFlow(child);   // 流式排布：菜单从左到右跟随光标
			};
			(one(c), ...);
		}, children);
		ImGui::EndMainMenuBar();
		// 主菜单栏是浮顶独立窗口：宿主光标下移，防重叠
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetFrameHeight());
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ Popup / PopupModal ============

template<FixedString Id, class... Children>
struct Popup {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	bool open = false;              // 置 true 请求打开；绘制时消费并清回 false
	bool alive = false;             // 上一帧弹窗是否仍打开（shouldRender 用，免查 ID 栈）
	ImGuiWindowFlags flags = 0;
	ImGuiPopupFlags openFlags = 0;
	std::string idname;
	// 上一帧弹窗是否可见：关闭时不占布局（弹窗本身是浮层，hint 关闭时返回 0）
	mutable bool lastOpen = false;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	// 打开或已打开时才需要提交（关闭状态不空转）
	bool shouldRender() const { return open || alive; }

	void draw(const Rect& r) {
		const char* pid = idname.empty() ? id.data : idname.c_str();
		if (open) {
			ImGui::OpenPopup(pid, openFlags);
			open = false;
		}
		if (!ImGui::BeginPopup(pid, flags)) {
			alive = false;
			lastOpen = false;
			return;
		}
		alive = true;
		lastOpen = true;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).visible) drawFlow(child);   // 弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		ImGui::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct PopupModal {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	bool open = false;              // 置 true 请求打开；绘制时消费并清回 false
	bool alive = false;             // 上一帧弹窗是否仍打开
	ImGuiWindowFlags flags = 0;
	ImGuiPopupFlags openFlags = 0;
	bool* windowOpen = nullptr;      // 非空时显示原生关闭按钮并回写状态
	std::string idname;
	// 上一帧弹窗是否可见：关闭时不占布局
	mutable bool lastOpen = false;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	bool shouldRender() const { return open || alive; }

	void draw(const Rect& r) {
		const char* pid = idname.empty() ? id.data : idname.c_str();
		if (open) {
			ImGui::OpenPopup(pid, openFlags);
			open = false;
		}
		if (!ImGui::BeginPopupModal(pid, windowOpen, flags)) {
			alive = false;
			lastOpen = false;
			return;
		}
		alive = true;
		lastOpen = true;
		// ESC 是模态弹窗的通用关闭键：框架统一处理
		if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).visible) drawFlow(child);   // 模态弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		ImGui::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 表格 ============

template<FixedString Id>
struct TextTable {
	static constexpr auto id = Id;

	const char* const* headers = nullptr;
	int headerCount = 0;
	const std::vector<std::vector<std::string>>* rows = nullptr;
	std::string idname;
	ImGuiTableFlags flags = ImGuiTableFlags_Borders;
	ImVec2 outerSize{0.0f, 0.0f};
	bool showHeaders = true;
	float rowMinHeight = 0.0f;

	Size hint(const Size& avail) const {
		const int n = rows ? static_cast<int>(rows->size()) : 0;
		const float line = ImGui::GetTextLineHeightWithSpacing();
		return Size{avail.w, static_cast<float>(n + 1) * (line + 4.0f) + 8.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!headers || !rows || headerCount <= 0) return;
		const char* tid = idname.empty() ? id.data : idname.c_str();
		if (!ImGui::BeginTable(tid, headerCount, flags, outerSize)) return;
		for (int i = 0; i < headerCount; ++i) ImGui::TableSetupColumn(headers[i]);
		if (showHeaders) ImGui::TableHeadersRow();
		for (const auto& row : *rows) {
			ImGui::TableNextRow(0, rowMinHeight);
			for (int i = 0; i < headerCount; ++i) {
				ImGui::TableNextColumn();
				if (static_cast<int>(row.size()) > i) ImGui::TextUnformatted(row[i].c_str());
			}
		}
		ImGui::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct FnTable {
	static constexpr auto id = Id;

	const char* const* headers = nullptr;
	int headerCount = 0;
	int rowCount = 0;
	std::function<std::string(int, int)> cell;
	std::function<void(int, int)> cellWidget;
	std::string idname;
	ImGuiTableFlags flags = ImGuiTableFlags_Borders;
	ImVec2 outerSize{0.0f, 0.0f};
	bool showHeaders = true;
	float rowMinHeight = 0.0f;

	template<class F>
	void setCell(F&& fn) { cell = std::forward<F>(fn); }
	template<class F>
	void setCellWidget(F&& fn) { cellWidget = std::forward<F>(fn); }

	Size hint(const Size& avail) const {
		const float line = ImGui::GetTextLineHeightWithSpacing();
		return Size{avail.w, static_cast<float>(rowCount + 1) * (line + 4.0f) + 8.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!headers || (!cell && !cellWidget) || headerCount <= 0) return;
		const char* tid = idname.empty() ? id.data : idname.c_str();
		if (!ImGui::BeginTable(tid, headerCount, flags, outerSize)) return;
		for (int i = 0; i < headerCount; ++i) ImGui::TableSetupColumn(headers[i]);
		if (showHeaders) ImGui::TableHeadersRow();
		for (int r = 0; r < rowCount; ++r) {
			ImGui::TableNextRow(0, rowMinHeight);
			for (int c = 0; c < headerCount; ++c) {
				ImGui::TableNextColumn();
				if (cellWidget) cellWidget(r, c);
				else ImGui::TextUnformatted(cell(r, c).c_str());
			}
		}
		ImGui::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 通用表格作用域：列定义由控件持有，行内容回调可提交任意 ImGui 控件。
template<FixedString Id>
struct Table {
	struct Column {
		std::string label;
		ImGuiTableColumnFlags flags = 0;
		float width = 0.0f;
		ImGuiID userId = 0;
	};

	static constexpr auto id = Id;
	std::string idname;
	std::vector<Column> columns;
	std::function<void(int)> row;
	int rowCount = 0;
	ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
	ImVec2 outerSize{0.0f, 0.0f};
	int freezeCols = 0;
	int freezeRows = 0;
	bool showHeaders = true;
	bool angledHeaders = false;        // 列需带 ImGuiTableColumnFlags_AngledHeader
	std::vector<bool> columnEnabled;   // 需启用 ImGuiTableFlags_Hideable
	std::function<void()> headerRow;   // 自定义表头；为空时用默认/斜表头
	float rowMinHeight = 0.0f;

	Size hint(const Size& avail) const {
		const float line = ImGui::GetTextLineHeightWithSpacing();
		const float rows = static_cast<float>(rowCount) * std::max(line, rowMinHeight);
		return Size{avail.w, rows + (showHeaders ? line : 0.0f) + 8.0f};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (columns.empty() || !row) return;
		const char* tid = idname.empty() ? id.data : idname.c_str();
		const int count = static_cast<int>(columns.size());
		if (!ImGui::BeginTable(tid, count, flags, outerSize)) return;
		for (const Column& column : columns) {
			ImGui::TableSetupColumn(column.label.c_str(), column.flags, column.width, column.userId);
		}
		if (freezeCols > 0 || freezeRows > 0) ImGui::TableSetupScrollFreeze(freezeCols, freezeRows);
		if (columnEnabled.size() == columns.size()) {
			for (int i = 0; i < count; ++i) ImGui::TableSetColumnEnabled(i, columnEnabled[static_cast<std::size_t>(i)]);
		}
		if (showHeaders) {
			if (headerRow) headerRow();
			else if (angledHeaders) ImGui::TableAngledHeadersRow();
			else ImGui::TableHeadersRow();
		}
		for (int r = 0; r < rowCount; ++r) {
			ImGui::TableNextRow(0, rowMinHeight);
			row(r);
		}
		ImGui::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
