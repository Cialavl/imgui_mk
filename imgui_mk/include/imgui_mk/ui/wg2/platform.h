#pragma once
// Mk::wg2 平台集成：用系统文件管理器打开路径（Windows）。
//
// 关键实现约束（踩过的坑）：
//   1) 不要 `CreateProcess(explorer.exe ...)`：从受限会话/作业（IDE、沙箱、远程会话、部分启动器）里
//      直接拉起 explorer.exe 会以 0xC0000142（DLL 初始化失败）退出，并弹出
//      「explorer.exe - Application Error：应用程序无法正常启动(0xc0000142)」对话框。
//   2) 首选 `SHOpenFolderAndSelectItems`：shell 官方接口，进程内调用、不创建新进程，
//      由已在运行的资源管理器完成打开（文件会同时选中）。
//   3) 兜底 `ShellExecuteW(L"open", ...)`：交给 shell 的 open 动词。
//      注意它的返回值：>32 才是成功，5 表示 SE_ERR_ACCESSDENIED（权限被拒），2/3 表示找不到。
//   4) 打开「文件」不要直接交给 Shell：会对默认关联程序做 DDE 握手，程序不响应时会阻塞约 30 秒。
//      因此文件一律「打开所在目录并选中」。
//   5) 这些接口依赖调用线程有窗口（DDE/shell 转交），**必须在 UI 线程同步调用**，不要放后台线程。
#include <string>
#include <string_view>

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
#endif

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace Mk::wg2 {

#ifdef _WIN32
	// UTF-8 → 宽字符（Windows API 路径参数）
	inline std::wstring utf8ToWide(std::string_view s) {
		if(s.empty()) return {};
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		if(n <= 0) return {};
		std::wstring w(static_cast<std::size_t>(n), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
		return w;
	}

	inline bool pathExistsW(const std::wstring& w) {
		return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
	}

	inline bool pathIsDirectoryW(const std::wstring& w) {
		const DWORD attr = GetFileAttributesW(w.c_str());
		return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	// 运行环境诊断：进程是否在受限作业（沙箱/启动器/IDE 终端）里 —— 这类环境禁止 shell 打开目录。
	inline std::string processSandboxHint() {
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

	// 资源管理器打开：目录 → 打开该目录；文件 → 打开所在目录并选中它。
	// 失败返回 false；error（可选）写入失败原因（便于上层提示/排查）。
	inline bool revealInExplorer(const std::string& utf8Path, std::string* error = nullptr) {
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
	inline bool setClipboardText(const std::string& utf8Text) {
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
	inline bool openExternally(const std::string& utf8Path, std::string* error = nullptr) {
		const std::wstring wide = utf8ToWide(utf8Path);
		if(wide.empty() || !pathExistsW(wide)) { if(error) *error = "路径不存在"; return false; }
		const HINSTANCE result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		const INT_PTR code = reinterpret_cast<INT_PTR>(result);
		if(code > 32) return true;
		if(error) *error = "ShellExecuteW=" + std::to_string(static_cast<long long>(code));
		return false;
	}
#else
	inline bool revealInExplorer(const std::string&, std::string* error = nullptr) {
		if(error) *error = "当前平台不支持";
		return false;
	}
	inline bool openExternally(const std::string&, std::string* error = nullptr) {
		if(error) *error = "当前平台不支持";
		return false;
	}
#endif

} // namespace Mk::wg2
