export module mkui:util;
import std;

// mkui:util —— 通用工具分区（迁移自 include/imgui_mk/ui/wg2/i18n.h、motion.h、
// platform.h 与 include/string_mk/mk_string.h）。
//
// 纯标准库逻辑（i18n / 动效 / 定容字符串）在本接口分区内联实现；平台集成
// （资源管理器打开路径、系统剪贴板）的原生实体在 src/platform_impl.cpp，
// 本分区只暴露 std::string 签名，公开接口不出现任何 Windows 类型。

export namespace Mk::wg2 {

// ============ 国际化（i18n.h）：key → 文本表；未命中回退 key 本身 ============

inline std::unordered_map<std::string, std::string>& translations() {
	static std::unordered_map<std::string, std::string> table;
	return table;
}

inline void clearTranslations() { translations().clear(); }

inline void setTranslation(const char* key, const char* text) {
	if (!key) return;
	translations()[key] = text ? text : "";
}

inline void setTranslations(std::initializer_list<std::pair<const char*, const char*>> list) {
	for (const auto& kv : list) setTranslation(kv.first, kv.second);
}

inline const char* tr(const char* key) {
	if (!key) return "";
	const auto& table = translations();
	const auto it = table.find(key);
	return it == table.end() ? key : it->second.c_str();
}

inline std::string trStr(const std::string& key) { return tr(key.c_str()); }

// ============ 动效（motion.h）：缓动函数 + 帧率无关的趋近 + 定时过渡 ============

inline float clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * clamp01(t); }

inline float easeOutCubic(float t) {
	t = clamp01(t);
	const float u = 1.0f - t;
	return 1.0f - u * u * u;
}

inline float easeInOutCubic(float t) {
	t = clamp01(t);
	return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

// 指数趋近：与帧率无关，适合 hover/展开等"跟随目标"的动画
struct Motion {
	float value = 0.0f;

	void toward(float target, float speed, float dt) {
		if (speed <= 0.0f || dt <= 0.0f) return;
		const float k = 1.0f - std::exp(-speed * dt);
		value += (target - value) * k;
	}

	void snap(float v) { value = v; }
};

// 定时过渡：from → to，duration 秒；value() 用 easeOutCubic
struct Transition {
	float from = 0.0f;
	float to = 1.0f;
	float duration = 0.3f;
	float elapsed = 0.0f;
	bool running = false;

	void start(float a, float b, float dur) {
		from = a;
		to = b;
		duration = dur > 0.0f ? dur : 0.0001f;
		elapsed = 0.0f;
		running = true;
	}

	void update(float dt) {
		if (!running) return;
		elapsed += dt;
		if (elapsed >= duration) running = false;
	}

	float t() const { return running ? clamp01(elapsed / duration) : 1.0f; }
	float value() const { return lerp(from, to, easeOutCubic(t())); }
};

// ============ 平台集成（platform.h）：用系统文件管理器打开路径（Windows） ============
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
//
// 原生实体（Win32/Shell 与 UTF-8 ↔ 宽字符桥接）只在 src/platform_impl.cpp；
// 本接口只保留公开入口，签名全部使用 std::string。

// 资源管理器打开：目录 → 打开该目录；文件 → 打开所在目录并选中它。
// 失败返回 false；error（可选）写入失败原因（便于上层提示/排查）。
bool revealInExplorer(const std::string& utf8Path, std::string* error = nullptr);

// 用默认关联程序打开文件（或目录）：交给 shell，不自己拉起进程。
// 注意：打开文件时 shell 可能做 DDE 握手，若默认程序不响应会阻塞（最坏 ~30s），不要在关键路径用。
bool openExternally(const std::string& utf8Path, std::string* error = nullptr);

// 写系统剪贴板（UTF-8 文本）；失败返回 false。用于「打开失败时把路径复制给用户」这类降级路径。
bool setClipboardText(const std::string& utf8Text);

} // namespace Mk::wg2

// ============ 定容字符串（string_mk/mk_string.h） ============

// mk::string<N>：定容量字符串（栈上缓冲区，无堆分配）。
// 不变量：m_Buf[m_Size] == '\0'（缓冲区永远以终止符结尾），m_Size == strlen。
// 溢出策略：内容长度超过 N-1 时 std::exit(EXIT_FAILURE)（与历史行为一致，
// death test 覆盖）。
export namespace mk {
	namespace detail {
		// 限长 strlen：最多扫 maxLen 字节（未终止入参防越界读，可移植不依赖 POSIX strnlen）
		inline std::size_t clampedLen(const char* s, std::size_t maxLen) {
			std::size_t n = 0;
			while(n < maxLen && s[n] != '\0') ++n;
			return n;
		}

		// 定容字符串溢出的终止路径：EXIT_FAILURE 是 C 宏，模块接口单元不能包含 C 头 <cstdlib>，
		// 因此把 std::exit(EXIT_FAILURE) 放到实现单元（src/platform_impl.cpp，全局模块片段
		// 包含 <cstdlib>）里，保持历史行为与 death test 语义不变。
		[[noreturn]] void exitFailure();
	}

	template<std::size_t N = 15>
	class string {
	public:
		string() {
			clear();
		}

		// 从 C 字符串构造：按真实内容长度判断（strnlen 截到 N 防止未终止入参越界读）
		string(const char* str) {
			if(!str) {
				clear();
				return;
			}
			assign(str, detail::clampedLen(str, N));
		}

		string(const string& str) {
			assign(str.m_Buf, str.m_Size);
		}

		string(string&& str) noexcept {
			assign(str.m_Buf, str.m_Size);
			str.clear();   // 源保持"空但有效"状态（可析构/可复用）
		}

		// 跨容量拷贝：容量不同只看内容长度（旧版按对方缓冲区容量判断，
		// string<32>("hi") 拷给 string<16> 会误杀进程）
		template<std::size_t M> requires (M != N)
		string(const string<M>& str) {
			assign(str.data(), str.size());
		}

		template<std::size_t M> requires (M != N)
		string(string<M>&& str) noexcept {
			assign(str.data(), str.size());
			str.clear();
		}

		string& operator=(const string& str) {
			if(this == &str) return *this;
			assign(str.m_Buf, str.m_Size);
			return *this;
		}

		string& operator=(string&& str) noexcept {
			if(this == &str) return *this;
			assign(str.m_Buf, str.m_Size);
			str.clear();
			return *this;
		}

		string& operator=(const char* str) {
			if(!str) {
				clear();
				return *this;
			}
			assign(str, detail::clampedLen(str, N));
			return *this;
		}

		~string() = default;

		// —— 访问 ——

		const char* c_str() const { return m_Buf; }
		const char* data() const { return m_Buf; }
		std::size_t size() const { return m_Size; }
		std::size_t length() const { return m_Size; }
		bool empty() const { return m_Size == 0; }
		constexpr std::size_t capacity() const { return N - 1; }

		char& operator[](std::size_t pos) { return m_Buf[pos]; }             // 调用方保证 pos <= size
		const char& operator[](std::size_t pos) const { return m_Buf[pos]; }

		// 可写缓冲区访问（文本输入控件等需要 char* 的接口）
		char* data() { return m_Buf; }

		void clear() {
			m_Size = 0;
			m_Buf[0] = '\0';
		}

		void assign(const char* str) {
			if(!str) {
				clear();
				return;
			}
			assign(str, detail::clampedLen(str, N));
		}

		std::string std_str() const {
			return std::string(m_Buf, m_Size);
		}

		std::string_view str_view() const {
			return std::string_view(m_Buf, m_Size);
		}

		friend std::ostream& operator<<(std::ostream& os, const string& str) {
			return os.write(str.m_Buf, (std::streamsize)str.m_Size);
		}

	private:
		// 统一赋值利器：len > N-1 直接终止（溢出策略，见文件头注释）；
		// 否则 memcpy + 维护不变量。注意 memcpy 语义——内容绝不被当格式串
		void assign(const char* str, std::size_t len) {
			if(len > N - 1) {
				detail::exitFailure();
			}
			std::memcpy(m_Buf, str, len);
			m_Size = len;
			m_Buf[len] = '\0';
		}

		char m_Buf[N];
		std::size_t m_Size;
	};
} // namespace mk
