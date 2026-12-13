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

	const detail::RowProjection* applying{};
	ImGuiID storageId(MultiSelectModel* owner, int key) const {
		return static_cast<ImGuiID>(owner->storageIdFor ? owner->storageIdFor(key) : key);
	}
	static ImGuiID adapterStatic(ImGuiSelectionBasicStorage* self, int index) {
		auto* model = static_cast<MultiSelectModel*>(self->UserData);
		const auto* rows = model->impl_->applying;
		return model->impl_->storageId(model, rows ? rows->key(index) : index);
	}
	void configure(MultiSelectModel* owner) {
		selection.UserData = owner;
		selection.AdapterIndexToStorageId = &Impl::adapterStatic;
	}
	void apply(ImGuiMultiSelectIO* io, const detail::RowProjection* rows) {
		if (!io) return;
		if (!rows || io->Requests.empty()) return selection.ApplyRequests(io);
		// ImGui 保存稳定锚点，批量选择算法需要当前显示区间。过滤掉已移除的锚点。
		ImGuiMultiSelectIO mapped{};
		mapped.ItemsCount = io->ItemsCount;
		for (auto req : io->Requests) {
			if (req.Type == ImGuiSelectionRequestType_SetRange) {
				auto a = rows->position(int(req.RangeFirstItem)), b = rows->position(int(req.RangeLastItem));
				if (a < 0 || b < 0) continue;
				req.RangeFirstItem = std::min(a, b);
				req.RangeLastItem = std::max(a, b);
			}
			mapped.Requests.push_back(req);
		}
		struct Restore {
			Impl& self;
			const detail::RowProjection* previous;
			~Restore() { self.applying = previous; }
		} restore{*this, std::exchange(applying, rows)};
		selection.ApplyRequests(&mapped);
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

MultiSelectIo MultiSelectModel::begin(int itemsCount, const detail::RowProjection* rows) {
	impl_->configure(this);
	ImGuiMultiSelectFlags native = 0;
	if (flags & multiselectflags::ClearOnClickVoid) native |= ImGuiMultiSelectFlags_ClearOnClickVoid;
	if (flags & multiselectflags::ClearOnEscape) native |= ImGuiMultiSelectFlags_ClearOnEscape;
	ImGuiMultiSelectIO* io = ImGui::BeginMultiSelect(native, impl_->selection.Size, itemsCount);
	impl_->apply(io, rows);
	MultiSelectIo out;
	if (io) {
		out.rangeSrcItem = rows ? rows->position(int(io->RangeSrcItem)) : io->RangeSrcItem;
		out.navIdItem = rows ? rows->position(int(io->NavIdItem)) : io->NavIdItem;
		out.navIdSelected = io->NavIdSelected;
	}
	return out;
}

void MultiSelectModel::item(int key) const {
	ImGui::SetNextItemSelectionUserData(static_cast<ImGuiSelectionUserData>(key));
}

void MultiSelectModel::end(const detail::RowProjection* rows) {
	ImGuiMultiSelectIO* io = ImGui::EndMultiSelect();
	impl_->apply(io, rows);
	impl_->configure(this);
}

} // namespace Mk::wg2