module;
#include <imgui.h>

#include <SDL3/SDL.h>

module mkui;

import std;
import :types;
import :backend;
import :window;
import :controls_container;

// controls_container 分区的原生实现单元：
//   1) backend 未覆盖的少量原生操作（item 矩形 / IndentSpacing / WindowRounding /
//      带关闭按钮的折叠头 / 滚动调试打印），只在分区内部使用；
//   2) FileDialog 的 SDL3 异步选择与结果投递。

namespace Mk::wg2::detail {

Vec2 containerItemRectMin() {
	const ImVec2 p = ImGui::GetItemRectMin();
	return Vec2{p.x, p.y};
}

Vec2 containerItemRectMax() {
	const ImVec2 p = ImGui::GetItemRectMax();
	return Vec2{p.x, p.y};
}

float containerStyleIndentSpacing() { return ImGui::GetStyle().IndentSpacing; }

float containerStyleWindowRounding() { return ImGui::GetStyle().WindowRounding; }

namespace {
ImGuiTreeNodeFlags toImGuiTreeNodeFlags(TreeNodeFlags flags) {
	int out = 0;
	if (flags & treeflags::DefaultOpen) out |= ImGuiTreeNodeFlags_DefaultOpen;
	if (flags & treeflags::Framed) out |= ImGuiTreeNodeFlags_Framed;
	if (flags & treeflags::SpanAvailWidth) out |= ImGuiTreeNodeFlags_SpanAvailWidth;
	return static_cast<ImGuiTreeNodeFlags>(out);
}
} // namespace

// 带「可见性开关」的折叠头：非空 visible 时右侧出现关闭按钮（backend::CollapsingHeader 无此重载）
bool containerCollapsingHeaderVisible(std::string_view label, bool* visible, TreeNodeFlags flags) {
	std::string text(label);
	return ImGui::CollapsingHeader(text.c_str(), visible, toImGuiTreeNodeFlags(flags));
}

bool containerScrollDebugEnabled() {
	return std::getenv("MKUI_SCROLL_DEBUG") != nullptr;
}

void containerScrollDebugLog(const char* tag, float scrollY, float scrollMaxY) {
	std::printf("[scroll] %s y=%.1f max=%.1f\n", tag ? tag : "", scrollY, scrollMaxY);
	std::fflush(nullptr);
}

void containerScrollDebugLog(const char* tag, float scrollY, float scrollMaxY, float contentH, float windowH) {
	std::printf("[scroll] %s y=%.1f max=%.1f content=%.1f inner=%.1f\n",
		tag ? tag : "", scrollY, scrollMaxY, contentH, windowH);
	std::fflush(nullptr);
}

} // namespace Mk::wg2::detail

namespace Mk::wg2 {

void FileDialog::start(Kind kind, std::string title, std::vector<Filter> filters, std::string defaultName) {
	if (channel_->pending) return;
	struct Request {
		std::weak_ptr<Channel> channel;
		UiPoster poster;
		std::shared_ptr<Delivery> delivery;
		bool watched{};
		std::vector<Filter> filters;
		std::vector<SDL_DialogFileFilter> native;
		static void SDLCALL complete(void* payload, const char* const* paths, int) noexcept {
			std::unique_ptr<Request> request(static_cast<Request*>(payload));
			auto& result = request->delivery->result;
			try {
				if (!paths) {
					result.status = Status::Failed;
					result.error = SDL_GetError();
				} else if (*paths) {
					// SDL 在回调结束后释放列表，全部复制成功后再交给 UI 线程。
					std::vector<std::string> selected;
					for (auto p = paths; *p; ++p) selected.emplace_back(*p);
					result.path = selected.front();
					result.paths = std::move(selected);
					result.status = Status::Selected;
				}
			} catch (...) { result.status = Status::Failed; }
			request->delivery->done.store(true, std::memory_order_release);
			if (request->watched) FileDialog::deliver(request->poster, request->channel, request->delivery);
			else backend::PostEmptyEvent();
		}
	};
	auto request = std::make_unique<Request>();
	request->channel = channel_;
	request->poster = channel_->poster;
	request->watched = bool(channel_->host);
	request->delivery = std::make_shared<Delivery>();
	request->filters = std::move(filters);
	for (auto& filter : request->filters) {
		// SDL accepts "txt;md" and "*", while the public API accepts "*.txt;*.md" and "*.*".
		for (auto pos = filter.pattern.find("*."); pos != std::string::npos; pos = filter.pattern.find("*."))
			filter.pattern.erase(pos, 2);
		request->native.push_back({filter.name.c_str(), filter.pattern.c_str()});
	}
	channel_->pending = request->delivery;
	channel_->error.clear();
	auto* owner = channel_->host ? SDL_GetWindowFromID(channel_->host()) : SDL_GetKeyboardFocus();
	const auto props = SDL_CreateProperties();
	if (!props || !owner || !SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, owner)
		|| !SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title.c_str())
		|| (kind == Kind::OpenMultiple && !SDL_SetBooleanProperty(props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, true))
		|| (!defaultName.empty() && !SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, defaultName.c_str()))
		|| (!request->native.empty() && (!SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, request->native.data())
			|| !SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, request->native.size())))) {
		if (!owner) SDL_SetError("MKUI: dialog owner unavailable");
		Request::complete(request.release(), nullptr, -1);
		if (props) SDL_DestroyProperties(props);
		return;
	}
	const auto type = kind == Kind::Folder ? SDL_FILEDIALOG_OPENFOLDER :
		kind == Kind::Save ? SDL_FILEDIALOG_SAVEFILE : SDL_FILEDIALOG_OPENFILE;
	SDL_ShowFileDialogWithProperties(type, Request::complete, request.release(), props);
	SDL_DestroyProperties(props);
}


} // namespace Mk::wg2
