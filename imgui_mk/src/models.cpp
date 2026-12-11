module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;

namespace Mk::wg2 {

// ============ 列表裁剪器 ============

struct ListClipper::Impl {
	ImGuiListClipper clipper;
};

ListClipper::ListClipper() : impl_(std::make_unique<Impl>()) {}
ListClipper::~ListClipper() = default;

void ListClipper::begin(int itemsCount, float itemHeight) { impl_->clipper.Begin(itemsCount, itemHeight); }
void ListClipper::includeItem(int index) { impl_->clipper.IncludeItemByIndex(index); }
bool ListClipper::step() { return impl_->clipper.Step(); }
int ListClipper::displayStart() const { return impl_->clipper.DisplayStart; }
int ListClipper::displayEnd() const { return impl_->clipper.DisplayEnd; }

// ============ 搜索过滤框 ============

struct SearchFilter::Impl {
	ImGuiTextFilter filter;
};

SearchFilter::SearchFilter() : impl_(std::make_unique<Impl>()) {}
SearchFilter::~SearchFilter() = default;

bool SearchFilter::draw(std::string_view label, float width) {
	if (width > 0.0f) ImGui::SetNextItemWidth(width);
	std::string l(label);
	return impl_->filter.Draw(l.c_str());
}
bool SearchFilter::passFilter(std::string_view text) const {
	std::string copy(text);
	return impl_->filter.PassFilter(copy.c_str());
}
bool SearchFilter::active() const { return impl_->filter.IsActive(); }
void SearchFilter::clear() { impl_->filter.Clear(); }
std::string SearchFilter::preview() const { return std::string(impl_->filter.InputBuf); }

// ============ 多选模型 ============

struct MultiSelectModel::Impl {
	ImGuiSelectionBasicStorage selection;

	static ImGuiID adapterStatic(ImGuiSelectionBasicStorage* self, int index) {
		auto* model = static_cast<MultiSelectModel*>(self->UserData);
		if (model && model->storageIdFor) return static_cast<ImGuiID>(model->storageIdFor(index));
		return static_cast<ImGuiID>(index);
	}

	void configure(MultiSelectModel* owner) {
		selection.UserData = owner;
		selection.AdapterIndexToStorageId = &Impl::adapterStatic;
	}

	ImGuiID storageId(MultiSelectModel* owner, int index) const {
		if (owner->storageIdFor) return static_cast<ImGuiID>(owner->storageIdFor(index));
		return static_cast<ImGuiID>(index);
	}
};

MultiSelectModel::MultiSelectModel() : impl_(std::make_unique<Impl>()) {
	impl_->configure(this);
}
MultiSelectModel::~MultiSelectModel() = default;

int MultiSelectModel::size() { return impl_->selection.Size; }
bool MultiSelectModel::empty() { return impl_->selection.Size == 0; }
void MultiSelectModel::clear() {
	impl_->selection.Clear();
	impl_->configure(this);
}
bool MultiSelectModel::contains(int index) {
	impl_->configure(this);
	return impl_->selection.Contains(impl_->storageId(this, index));
}
void MultiSelectModel::setSelected(int index, bool selected) {
	impl_->configure(this);
	impl_->selection.SetItemSelected(impl_->storageId(this, index), selected);
}

MultiSelectIo MultiSelectModel::begin(int itemsCount) {
	impl_->configure(this);
	ImGuiMultiSelectFlags native = 0;
	if (flags & multiselectflags::ClearOnClickVoid) native |= ImGuiMultiSelectFlags_ClearOnClickVoid;
	if (flags & multiselectflags::ClearOnEscape) native |= ImGuiMultiSelectFlags_ClearOnEscape;
	ImGuiMultiSelectIO* io = ImGui::BeginMultiSelect(native, impl_->selection.Size, itemsCount);
	impl_->selection.ApplyRequests(io);
	MultiSelectIo out;
	if (io) {
		out.rangeSrcItem = static_cast<std::int64_t>(io->RangeSrcItem);
		out.navIdItem = static_cast<std::int64_t>(io->NavIdItem);
		out.navIdSelected = io->NavIdSelected;
	}
	return out;
}

void MultiSelectModel::item(int index) const {
	ImGui::SetNextItemSelectionUserData(static_cast<ImGuiSelectionUserData>(index));
}

void MultiSelectModel::end() {
	ImGuiMultiSelectIO* io = ImGui::EndMultiSelect();
	impl_->selection.ApplyRequests(io);
	impl_->configure(this);
}

} // namespace Mk::wg2