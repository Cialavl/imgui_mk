module;
#include <imgui.h>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shlwapi.h>
#pragma comment(lib, "ole32.lib")
#endif

module mkui;

import std;
import :types;
import :controls_container;

// controls_container 分区的原生实现单元：
//   1) backend 未覆盖的少量原生操作（item 矩形 / IndentSpacing / WindowRounding /
//      带关闭按钮的折叠头 / 滚动调试打印），只在分区内部使用；
//   2) FileDialog 的 Windows 异步 IFileDialog 实现（STA COM worker 线程）。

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

#ifdef _WIN32

namespace {

std::wstring toWide(const std::string& s) {
	if(s.empty()) return {};
	int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
	return w;
}

std::string toUtf8(const wchar_t* w) {
	if(!w) return {};
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s((size_t)(n > 0 ? n - 1 : 0), '\0');
	if(n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	return s;
}

void applyFilters(IFileDialog* dlg, const std::vector<FileDialog::Filter>& filters) {
	if(!dlg || filters.empty()) return;
	std::vector<std::wstring> names, pats;
	names.reserve(filters.size());
	pats.reserve(filters.size());
	for(const auto& f : filters) {
		names.push_back(toWide(f.name));
		pats.push_back(toWide(f.pattern));
	}
	std::vector<COMDLG_FILTERSPEC> specs;
	specs.reserve(filters.size());
	for(size_t i = 0; i < filters.size(); ++i) {
		specs.push_back({names[i].c_str(), pats[i].c_str()});
	}
	dlg->SetFileTypes((UINT)specs.size(), specs.data());
}

std::string resultPath(IFileDialog* dlg) {
	std::string result;
	IShellItem* item = nullptr;
	if(SUCCEEDED(dlg->GetResult(&item)) && item) {
		PWSTR p = nullptr;
		if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
			result = toUtf8(p);
			CoTaskMemFree(p);
		}
		item->Release();
	}
	return result;
}

} // namespace

void FileDialog::run(Kind kind, std::string title, std::vector<Filter> filters, std::string defaultName) {
	// worker 线程自备 STA COM（对话框需要），结束即卸载
	HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	std::string result;

	if(kind == Kind::Save) {
		IFileSaveDialog* dlg = nullptr;
		if(SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr,
			   CLSCTX_INPROC_SERVER, IID_IFileSaveDialog, (void**)&dlg))) {
			dlg->SetTitle(toWide(title).c_str());
			DWORD opts = 0;
			dlg->GetOptions(&opts);
			dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
			if(!defaultName.empty()) dlg->SetFileName(toWide(defaultName).c_str());
			applyFilters(dlg, filters);
			if(SUCCEEDED(dlg->Show(nullptr))) result = resultPath(dlg);
			dlg->Release();
		}
	}
	else {
		IFileOpenDialog* dlg = nullptr;
		if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
			   CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&dlg))) {
			dlg->SetTitle(toWide(title).c_str());
			DWORD opts = 0;
			dlg->GetOptions(&opts);
			opts |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
			opts |= (kind == Kind::Folder) ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST;
			dlg->SetOptions(opts);
			applyFilters(dlg, filters);
			if(SUCCEEDED(dlg->Show(nullptr))) result = resultPath(dlg);
			dlg->Release();
		}
	}

	if(SUCCEEDED(hrCo)) CoUninitialize();
	m_Path = std::move(result);
	m_State.store(State::Done, std::memory_order_release);
}

#else // !_WIN32

void FileDialog::run(Kind, std::string, std::vector<Filter>, std::string) {
	m_State.store(State::Done, std::memory_order_release);
}

#endif

} // namespace Mk::wg2
