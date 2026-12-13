module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;

namespace Mk::wg2::backend {

namespace {
ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }
ImGuiCond toImGuiCond(Cond c) { return c == Cond::Appearing ? ImGuiCond_Appearing : ImGuiCond_Always; }

ImGuiWindowFlags toImGuiWindowFlags(WindowFlags flags) {
	int out = 0;
	if (flags & winflags::NoTitleBar) out |= ImGuiWindowFlags_NoTitleBar;
	if (flags & winflags::NoResize) out |= ImGuiWindowFlags_NoResize;
	if (flags & winflags::NoMove) out |= ImGuiWindowFlags_NoMove;
	if (flags & winflags::NoCollapse) out |= ImGuiWindowFlags_NoCollapse;
	if (flags & winflags::NoBringToFrontOnFocus) out |= ImGuiWindowFlags_NoBringToFrontOnFocus;
	if (flags & winflags::NoScrollbar) out |= ImGuiWindowFlags_NoScrollbar;
	if (flags & winflags::NoScrollWithMouse) out |= ImGuiWindowFlags_NoScrollWithMouse;
	if (flags & winflags::NoNavFocus) out |= ImGuiWindowFlags_NoNavFocus;
	if (flags & winflags::NoBackground) out |= ImGuiWindowFlags_NoBackground;
	if (flags & winflags::NoSavedSettings) out |= ImGuiWindowFlags_NoSavedSettings;
	if (flags & winflags::AlwaysAutoResize) out |= ImGuiWindowFlags_AlwaysAutoResize;
	if (flags & winflags::AlwaysVerticalScrollbar) out |= ImGuiWindowFlags_AlwaysVerticalScrollbar;
	if (flags & winflags::HorizontalScrollbar) out |= ImGuiWindowFlags_HorizontalScrollbar;
	if (flags & winflags::MenuBar) out |= ImGuiWindowFlags_MenuBar;
	return static_cast<ImGuiWindowFlags>(out);
}

ImGuiChildFlags toImGuiChildFlags(ChildFlags flags) {
	int out = 0;
	if (flags & childflags::Borders) out |= ImGuiChildFlags_Borders;
	if (flags & childflags::AlwaysUseWindowPadding) out |= ImGuiChildFlags_AlwaysUseWindowPadding;
	return static_cast<ImGuiChildFlags>(out);
}

ImGuiTabBarFlags toImGuiTabBarFlags(TabBarFlags flags) {
	int out = 0;
	if (flags & tabbarflags::Reorderable) out |= ImGuiTabBarFlags_Reorderable;
	if (flags & tabbarflags::FittingPolicyScroll) out |= ImGuiTabBarFlags_FittingPolicyScroll;
	return static_cast<ImGuiTabBarFlags>(out);
}

ImGuiTabItemFlags toImGuiTabItemFlags(TabItemFlags flags) {
	int out = 0;
	if (flags & tabitemflags::NoReorder) out |= ImGuiTabItemFlags_NoReorder;
	if (flags & tabitemflags::SetSelected) out |= ImGuiTabItemFlags_SetSelected;
	if (flags & tabitemflags::Trailing) out |= ImGuiTabItemFlags_Trailing;
	if (flags & tabitemflags::UnsavedDocument) out |= ImGuiTabItemFlags_UnsavedDocument;
	return static_cast<ImGuiTabItemFlags>(out);
}

ImGuiTableFlags toImGuiTableFlags(TableFlags flags) {
	int out = 0;
	if (flags & tableflags::Borders) out |= ImGuiTableFlags_Borders;
	if (flags & tableflags::BordersInnerV) out |= ImGuiTableFlags_BordersInnerV;
	if (flags & tableflags::Hideable) out |= ImGuiTableFlags_Hideable;
	if (flags & tableflags::Reorderable) out |= ImGuiTableFlags_Reorderable;
	if (flags & tableflags::Resizable) out |= ImGuiTableFlags_Resizable;
	if (flags & tableflags::RowBg) out |= ImGuiTableFlags_RowBg;
	if (flags & tableflags::ScrollY) out |= ImGuiTableFlags_ScrollY;
	if (flags & tableflags::Sortable) out |= ImGuiTableFlags_Sortable;
	if (flags & tableflags::SortTristate) out |= ImGuiTableFlags_SortTristate;
	return static_cast<ImGuiTableFlags>(out);
}

ImGuiTableColumnFlags toImGuiTableColumnFlags(TableColumnFlags flags) {
	int out = 0;
	if (flags & tablecolflags::AngledHeader) out |= ImGuiTableColumnFlags_AngledHeader;
	if (flags & tablecolflags::DefaultSort) out |= ImGuiTableColumnFlags_DefaultSort;
	if (flags & tablecolflags::WidthFixed) out |= ImGuiTableColumnFlags_WidthFixed;
	if (flags & tablecolflags::WidthStretch) out |= ImGuiTableColumnFlags_WidthStretch;
	return static_cast<ImGuiTableColumnFlags>(out);
}

ImGuiPopupFlags toImGuiPopupFlags(PopupFlags flags) {
	int out = 0;
	if (flags & popupflags::MouseButtonLeft) out |= ImGuiPopupFlags_MouseButtonLeft;
	else if (flags & popupflags::MouseButtonRight) out |= ImGuiPopupFlags_MouseButtonRight;
	if (flags & popupflags::NoOpenOverItems) out |= ImGuiPopupFlags_NoOpenOverItems;
	return static_cast<ImGuiPopupFlags>(out);
}

ImGuiComboFlags toImGuiComboFlags(ComboFlags flags) {
	int out = 0;
	if (flags & comboflags::HeightSmall) out |= ImGuiComboFlags_HeightSmall;
	return static_cast<ImGuiComboFlags>(out);
}

ImGuiDragDropFlags toImGuiDragDropFlags(DragDropFlags flags) {
	int out = 0;
	if (flags & dragdropflags::SourceAllowNullID) out |= ImGuiDragDropFlags_SourceAllowNullID;
	return static_cast<ImGuiDragDropFlags>(out);
}

ImGuiMultiSelectFlags toImGuiMultiSelectFlags(MultiSelectFlags flags) {
	int out = 0;
	if (flags & multiselectflags::ClearOnClickVoid) out |= ImGuiMultiSelectFlags_ClearOnClickVoid;
	if (flags & multiselectflags::ClearOnEscape) out |= ImGuiMultiSelectFlags_ClearOnEscape;
	return static_cast<ImGuiMultiSelectFlags>(out);
}

SortDirection fromImGuiSortDirection(ImGuiSortDirection dir) {
	switch (dir) {
	case ImGuiSortDirection_Ascending: return SortDirection::Ascending;
	case ImGuiSortDirection_Descending: return SortDirection::Descending;
	default: return SortDirection::None;
	}
}
} // namespace

// ============ 通用作用域 ============

void BeginDisabled(bool disabled) { ImGui::BeginDisabled(disabled); }
void EndDisabled() { ImGui::EndDisabled(); }
void BeginGroup() { ImGui::BeginGroup(); }
void EndGroup() { ImGui::EndGroup(); }
bool BeginChild(std::string_view id, Vec2 size, ChildFlags childFlags, WindowFlags windowFlags) {
	std::string l(id);
	return ImGui::BeginChild(l.c_str(), toIm(size), toImGuiChildFlags(childFlags), toImGuiWindowFlags(windowFlags));
}
void EndChild() { ImGui::EndChild(); }

// ============ 页签 ============

bool BeginTabBar(std::string_view id, TabBarFlags flags) {
	std::string l(id);
	return ImGui::BeginTabBar(l.c_str(), toImGuiTabBarFlags(flags));
}
void EndTabBar() { ImGui::EndTabBar(); }
bool BeginTabItem(std::string_view label, TabItemFlags flags) {
	std::string l(label);
	return ImGui::BeginTabItem(l.c_str(), nullptr, toImGuiTabItemFlags(flags));
}
void EndTabItem() { ImGui::EndTabItem(); }
void SetTabItemClosed(std::string_view tabOrDockedWindowLabel) {
	std::string l(tabOrDockedWindowLabel);
	ImGui::SetTabItemClosed(l.c_str());
}

// ============ 菜单 ============

bool BeginMenu(std::string_view label) {
	std::string l(label);
	return ImGui::BeginMenu(l.c_str());
}
void EndMenu() { ImGui::EndMenu(); }
bool BeginMenuBar() { return ImGui::BeginMenuBar(); }
void EndMenuBar() { ImGui::EndMenuBar(); }
bool BeginMainMenuBar() { return ImGui::BeginMainMenuBar(); }
void EndMainMenuBar() { ImGui::EndMainMenuBar(); }

// ============ 弹窗 ============

bool BeginPopup(std::string_view id, PopupFlags flags) {
	std::string l(id);
	return ImGui::BeginPopup(l.c_str(), toImGuiPopupFlags(flags));
}
bool BeginPopupModal(std::string_view id, bool* open, PopupFlags flags) {
	std::string l(id);
	return ImGui::BeginPopupModal(l.c_str(), open, toImGuiPopupFlags(flags));
}
bool BeginPopupContextItem(std::string_view id, PopupFlags flags) {
	std::string l(id);
	return ImGui::BeginPopupContextItem(l.empty() ? nullptr : l.c_str(), toImGuiPopupFlags(flags));
}
bool BeginPopupContextWindow(std::string_view id, PopupFlags flags) {
	std::string l(id);
	return ImGui::BeginPopupContextWindow(l.empty() ? nullptr : l.c_str(), toImGuiPopupFlags(flags));
}
bool BeginPopupContextVoid(std::string_view id, PopupFlags flags) {
	std::string l(id);
	return ImGui::BeginPopupContextVoid(l.empty() ? nullptr : l.c_str(), toImGuiPopupFlags(flags));
}
void OpenPopup(std::string_view id, PopupFlags flags) {
	std::string l(id);
	ImGui::OpenPopup(l.c_str(), toImGuiPopupFlags(flags));
}
void EndPopup() { ImGui::EndPopup(); }

// ============ 下拉框 / 列表框 ============

bool Combo(std::string_view label, int* currentItem, const char* const items[], int itemsCount,
	int popupMaxHeightInItems) {
	std::string l(label);
	return ImGui::Combo(l.c_str(), currentItem, items, itemsCount, popupMaxHeightInItems);
}
bool BeginCombo(std::string_view label, std::string_view previewValue, ComboFlags flags) {
	std::string l(label);
	std::string p(previewValue);
	return ImGui::BeginCombo(l.c_str(), p.c_str(), toImGuiComboFlags(flags));
}
void EndCombo() { ImGui::EndCombo(); }
bool BeginListBox(std::string_view label, Vec2 size) {
	std::string l(label);
	return ImGui::BeginListBox(l.c_str(), toIm(size));
}
void EndListBox() { ImGui::EndListBox(); }

// ============ 表格 ============

bool BeginTable(std::string_view id, int columns, TableFlags flags, Vec2 outerSize) {
	std::string l(id);
	return ImGui::BeginTable(l.c_str(), columns, toImGuiTableFlags(flags), toIm(outerSize));
}
void EndTable() { ImGui::EndTable(); }
void TableNextRow() { ImGui::TableNextRow(); }
bool TableNextColumn() { return ImGui::TableNextColumn(); }
bool TableSetColumnIndex(int column) { return ImGui::TableSetColumnIndex(column); }
void TableSetupColumn(std::string_view label, TableColumnFlags flags, float widthOrWeight, std::uint64_t userId) {
	std::string l(label);
	return ImGui::TableSetupColumn(l.c_str(), toImGuiTableColumnFlags(flags), widthOrWeight,
		static_cast<ImGuiID>(userId));
}
void TableSetupScrollFreeze(int columns, int rows) { ImGui::TableSetupScrollFreeze(columns, rows); }
void TableHeadersRow() { ImGui::TableHeadersRow(); }
void TableAngledHeadersRow() { ImGui::TableAngledHeadersRow(); }
void TableSetColumnEnabled(int column, bool enabled) { ImGui::TableSetColumnEnabled(column, enabled); }

SortState TableGetSortState() {
	SortState state;
	ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs();
	if (!specs) return state;
	state.dirty = specs->SpecsDirty;
	for (int i = 0; i < specs->SpecsCount; ++i) {
		const ImGuiTableColumnSortSpecs& spec = specs->Specs[i];
		state.specs.push_back(SortSpec{static_cast<int>(spec.ColumnUserID), fromImGuiSortDirection(spec.SortDirection)});
	}
	return state;
}

// ============ 拖放 ============

bool BeginDragDropSource(DragDropFlags flags) { return ImGui::BeginDragDropSource(toImGuiDragDropFlags(flags)); }
bool SetDragDropPayload(std::string_view type, const void* data, std::size_t size, Cond cond) {
	std::string t(type);
	return ImGui::SetDragDropPayload(t.c_str(), data, size, toImGuiCond(cond));
}
void EndDragDropSource() { ImGui::EndDragDropSource(); }
bool BeginDragDropTarget() { return ImGui::BeginDragDropTarget(); }
DragDropPayload AcceptDragDropPayload(std::string_view type, DragDropFlags flags) {
	std::string t(type);
	if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(t.c_str(), toImGuiDragDropFlags(flags))) {
		return DragDropPayload{std::string_view(static_cast<const char*>(payload->DataType)), payload->Data,
			static_cast<std::size_t>(payload->DataSize)};
	}
	return DragDropPayload{};
}
void EndDragDropTarget() { ImGui::EndDragDropTarget(); }

// ============ 多选 ============

MultiSelectIo BeginMultiSelect(MultiSelectFlags flags, int selectionSize, int itemsCount) {
	ImGuiMultiSelectIO* io = ImGui::BeginMultiSelect(toImGuiMultiSelectFlags(flags), selectionSize, itemsCount);
	MultiSelectIo out;
	if (io) {
		out.rangeSrcItem = static_cast<std::int64_t>(io->RangeSrcItem);
		out.navIdItem = static_cast<std::int64_t>(io->NavIdItem);
		out.navIdSelected = io->NavIdSelected;
	}
	return out;
}
void EndMultiSelect() { ImGui::EndMultiSelect(); }

} // namespace Mk::wg2::backend