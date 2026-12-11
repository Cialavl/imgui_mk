module;

// mkui:util 的实现单元：平台集成（Win32 / Shell）+ mk::string 的溢出终止路径。
//
// 本分区唯一接触 Windows SDK 的翻译单元：模块接口 modules/util.cppm 只声明
// std::string 签名的公开入口，因此公开模块文件集（CXX_MODULES）不需要任何原生头。
//
// 平台集成的行为约束（不要 CreateProcess(explorer.exe ...)、首选
// SHOpenFolderAndSelectItems、失败兜底 ShellExecuteW 等）见 modules/util.cppm
// 的「平台集成」注释，这里只放原生实体与 UTF-8 ↔ 宽字符桥接。

#include <cstdlib>   // EXIT_FAILURE：mk::string 溢出策略（模块接口单元不能包含 C 头）

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

module mkui;

import std;
import :util;

namespace mk::detail {

// 定容字符串溢出：保持历史行为（std::exit(EXIT_FAILURE)，death test 覆盖）。
// 声明在 modules/util.cppm 的 mk::detail 中，定义在此实现单元。
[[noreturn]] void exitFailure() { std::exit(EXIT_FAILURE); }

} // namespace mk::detail

namespace Mk::wg2 {

#ifdef _WIN32

namespace {

// UTF-8 → 宽字符（Windows API 路径参数）；只在实现单元内部使用。
std::wstring utf8ToWide(std::string_view s) {
	if(s.empty()) return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
	if(n <= 0) return {};
	std::wstring w(static_cast<std::size_t>(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
	return w;
}

bool pathExistsW(const std::wstring& w) {
	return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool pathIsDirectoryW(const std::wstring& w) {
	const DWORD attr = GetFileAttributesW(w.c_str());
	return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// 运行环境诊断：进程是否在受限作业（沙箱/启动器/IDE 终端）里 —— 这类环境禁止 shell 打开目录。
std::string processSandboxHint() {
	BOOL inJob = FALSE;
	IsProcessInJob(GetCurrentProcess(), nullptr, &inJob);
	if(!inJob) return {};
	JOBOBJECT_BASIC_UI_RESTRICTIONS ui{};
	bool uiRestricted = false;
	if(QueryInformationJobObject(nullptr, JobObjectBasicUIRestrictions, &ui, sizeof(ui), nullptr)) {
		uiRestricted = ui.UIRestrictionsClass != 0;
	}
	return uiRestricted
		? std::string("；进程运行在受限作业中（沙箱/启动器），请直接用资源管理器启动本程序")
		: std::string("；进程运行在作业对象中，若仍失败请直接用资源管理器启动本程序");
}

} // namespace

// 资源管理器打开：目录 → 打开该目录；文件 → 打开所在目录并选中它。
// 失败返回 false；error（可选）写入失败原因（便于上层提示/排查）。
bool revealInExplorer(const std::string& utf8Path, std::string* error) {
	const std::wstring wide = utf8ToWide(utf8Path);
	if(wide.empty()) { if(error) *error = "路径为空"; return false; }
	if(!pathExistsW(wide)) { if(error) *error = "路径不存在"; return false; }

	// 首选：shell 官方「打开并选中」接口（进程内，不新建 explorer.exe）
	HRESULT hrOpen = E_FAIL;
	{
		const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
		PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(wide.c_str());
		if(pidl) {
			hrOpen = SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
			ILFree(pidl);
		}
		if(SUCCEEDED(hrCom)) CoUninitialize();
		if(SUCCEEDED(hrOpen)) return true;
	}

	// 兜底：目录交给 shell 的 open 动词（文件则退到父目录）
	std::wstring target = wide;
	if(!pathIsDirectoryW(target)) {
		const std::size_t slash = target.find_last_of(L"\\/");
		if(slash == std::wstring::npos) { if(error) *error = "无法解析所在目录"; return false; }
		target.resize(slash);
		if(target.empty()) { if(error) *error = "无法解析所在目录"; return false; }
	}
	const HINSTANCE result = ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	const INT_PTR code = reinterpret_cast<INT_PTR>(result);
	if(code > 32) return true;
	if(error) {
		char buf[512];
		const char* reason = code == 5 ? "拒绝访问（权限/会话限制）"
			: code == 2 ? "找不到文件"
			: code == 3 ? "找不到路径"
			: code == 31 ? "没有关联程序"
			: "未知错误";
		std::snprintf(buf, sizeof(buf),
			"SHOpenFolderAndSelectItems=0x%08lX, ShellExecuteW=%lld（%s）",
			static_cast<unsigned long>(hrOpen), static_cast<long long>(code), reason);
		const std::string hint = processSandboxHint();
		if(!hint.empty()) {
			std::strncat(buf, hint.c_str(), sizeof(buf) - std::strlen(buf) - 1);
		}
		*error = buf;
	}
	return false;
}

// 写系统剪贴板（UTF-8 文本）；失败返回 false。用于「打开失败时把路径复制给用户」这类降级路径。
bool setClipboardText(const std::string& utf8Text) {
	const std::wstring wide = utf8ToWide(utf8Text);
	if(!OpenClipboard(nullptr)) return false;
	EmptyClipboard();
	bool ok = false;
	const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
	if(HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
		if(void* dst = GlobalLock(mem)) {
			std::memcpy(dst, wide.c_str(), bytes);
			GlobalUnlock(mem);
			ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
		}
		if(!ok) GlobalFree(mem);
	}
	CloseClipboard();
	return ok;
}

// 用默认关联程序打开文件（或目录）：交给 shell，不自己拉起进程。
// 注意：打开文件时 shell 可能做 DDE 握手，若默认程序不响应会阻塞（最坏 ~30s），不要在关键路径用。
bool openExternally(const std::string& utf8Path, std::string* error) {
	const std::wstring wide = utf8ToWide(utf8Path);
	if(wide.empty() || !pathExistsW(wide)) { if(error) *error = "路径不存在"; return false; }
	const HINSTANCE result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	const INT_PTR code = reinterpret_cast<INT_PTR>(result);
	if(code > 32) return true;
	if(error) *error = "ShellExecuteW=" + std::to_string(static_cast<long long>(code));
	return false;
}

#else // 非 Windows：保持原头文件语义（不支持，写入错误原因）

bool revealInExplorer(const std::string&, std::string* error) {
	if(error) *error = "当前平台不支持";
	return false;
}

bool openExternally(const std::string&, std::string* error) {
	if(error) *error = "当前平台不支持";
	return false;
}

bool setClipboardText(const std::string&) { return false; }

#endif

} // namespace Mk::wg2
