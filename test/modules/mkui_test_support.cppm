export module mkui_test_support;
import std;
import mkui;

// 测试夹具模块：离线 ImGui 上下文 + 帧循环 + 输入注入（不依赖 GLFW/GL）。
// 公开接口用框架类型；原生上下文/字体图集等白盒操作在实现单元里完成。
// 白盒用例可以直接调用 Mk::wg2::backend:: 的框架化入口（随 mkui 导出）。

export namespace wg2test {

// ============ 原语（实现单元） ============

void createContext();
void destroyContext();
bool hasContext();
void setDisplaySize(Mk::wg2::Vec2 size);
void setDeltaTime(float dt);
void setKeyboardNavEnabled(bool on);
void addDefaultFont(float sizePixels);
void setupOfflineRenderer();
void setAtlasTextureId(std::uint64_t id);
std::uint64_t lastDrawTextureId();
int fontCount();
Mk::wg2::FontHandle fontAt(int index);
Mk::wg2::FontHandle defaultFontHandle();

void newFrame();
void renderFrame();
void beginHostWindow();
void endHostWindow();
void setNextWindowPos(Mk::wg2::Vec2 pos);
void setNextWindowSize(Mk::wg2::Vec2 size);

void injectMousePos(float x, float y);
void injectMouseButton(int button, bool down);
void injectKey(Mk::wg2::Key key, bool down);
void injectModifier(Mk::wg2::Modifier modifier, bool down);
void injectText(const char* utf8);

bool keyPressed(Mk::wg2::Key key, bool repeat = false);
bool modifierState(Mk::wg2::Modifier modifier);

// ============ Harness ============

struct Harness {
	Harness() {
		Mk::wg2::clearTextures();
		Mk::wg2::clearFonts();
		createContext();
		setDisplaySize(Mk::wg2::Vec2(800.0f, 600.0f));
		setDeltaTime(1.0f / 60.0f);
		addDefaultFont(16.0f);
		setupOfflineRenderer();
		Mk::wg2::applyTheme(Mk::wg2::Theme::dark());
	}

	~Harness() {
		if (hasContext()) destroyContext();
	}

	Harness(const Harness&) = delete;
	Harness& operator=(const Harness&) = delete;

	int frameCount() const { return frameCount_; }

	void enableKeyboardNav() { setKeyboardNavEnabled(true); }

	// 开一帧：默认建一个铺满显示区的宿主窗口
	void beginFrame(bool hostWindow = true) {
		newFrame();
		hostWindow_ = hostWindow;
		if (hostWindow_) {
			wg2test::setNextWindowPos(Mk::wg2::Vec2(0.0f, 0.0f));
			const Mk::wg2::backend::IoSnapshot io = Mk::wg2::backend::IO();
			wg2test::setNextWindowSize(io.displaySize);
			beginHostWindow();
		}
		inFrame_ = true;
	}

	void endFrame() {
		if (inFrame_ && hostWindow_) endHostWindow();
		renderFrame();
		inFrame_ = false;
		++frameCount_;
	}

	template <class F>
	void inFrame(F&& fn, bool hostWindow = true) {
		beginFrame(hostWindow);
		fn();
		endFrame();
	}

	template <class W>
	void layoutFrame(W& w, const Mk::wg2::Rect& r, bool hostWindow = true) {
		inFrame([&] { Mk::wg2::layout(w, r); }, hostWindow);
	}

	void mouseTo(float x, float y) { injectMousePos(x, y); }
	void mouseDown(int button = 0) { injectMouseButton(button, true); }
	void mouseUp(int button = 0) { injectMouseButton(button, false); }
	void keyDown(Mk::wg2::Key key) { injectKey(key, true); }
	void keyUp(Mk::wg2::Key key) { injectKey(key, false); }
	void modifierDown(Mk::wg2::Modifier modifier) { injectModifier(modifier, true); }
	void modifierUp(Mk::wg2::Modifier modifier) { injectModifier(modifier, false); }
	bool modifierHeld(Mk::wg2::Modifier modifier) { return modifierState(modifier); }
	bool keyHeld(Mk::wg2::Key key) { return keyPressed(key, false); }
	void typeText(const char* utf8) { injectText(utf8); }
	int fontSlots() const { return fontCount(); }
	Mk::wg2::FontHandle font(int index) const { return fontAt(index); }

	template <class F>
	void click(float x, float y, F&& frameBody) {
		inFrame(frameBody);
		mouseTo(x, y);
		inFrame(frameBody);
		mouseDown();
		inFrame(frameBody);
		mouseUp();
		inFrame(frameBody);
	}

private:
	bool inFrame_ = false;
	bool hostWindow_ = true;
	int frameCount_ = 0;
};

// 记录布局分配到的矩形（布局断言用），不产生任何绘制
template <Mk::wg2::FixedString Id>
struct RectProbe {
	static constexpr auto id = Id;

	float w = 0.0f, h = 0.0f;
	Mk::wg2::Rect last{};
	int drawCount = 0;

	Mk::wg2::Size hint(const Mk::wg2::Size&) const { return Mk::wg2::Size{w, h}; }
	Mk::wg2::Policy policy() const { return Mk::wg2::Policy{}; }
	void draw(const Mk::wg2::Rect& r) { last = r; ++drawCount; }
	Mk::wg2::ChromeSlot chromeSlot{};
};

// 绘制时刻钩子：控件画到自己时执行 fn
template <Mk::wg2::FixedString Id>
struct FnProbe {
	static constexpr auto id = Id;

	std::function<void()> fn;

	Mk::wg2::Size hint(const Mk::wg2::Size&) const { return Mk::wg2::Size{0.0f, 0.0f}; }
	Mk::wg2::Policy policy() const { return Mk::wg2::Policy{}; }
	void draw(const Mk::wg2::Rect&) { if (fn) fn(); }
	Mk::wg2::ChromeSlot chromeSlot{};
};

inline const char* const kItems[] = {"Alpha", "Beta", "Gamma"};

struct LambdaDrawer {
	int* calls = nullptr;
	void operator()() const { if (calls) ++(*calls); }
};

struct CaptureProbe {
	static constexpr auto id = Mk::wg2::Id("capture");
	float w = 10.0f, h = 10.0f;
	Mk::wg2::Rect* out = nullptr;

	Mk::wg2::Size hint(const Mk::wg2::Size&) const { return Mk::wg2::Size{w, h}; }
	Mk::wg2::Policy policy() const { return Mk::wg2::Policy{}; }
	void draw(const Mk::wg2::Rect& r) { if (out) *out = r; }
	Mk::wg2::ChromeSlot chromeSlot{};
};

// ============ 引擎层假窗口（不创建 GLFW/GL） ============

struct SharedState {
	int counter = 7;
};

struct OtherState {
	double value = 0.0;
};

struct LoopImpl {
	int renderCount = 0;
	int maxRenders = 0;
	bool closed = false;
	void render() { ++renderCount; }
	bool shouldClose() const { return closed || maxRenders == 0 || renderCount >= maxRenders; }
	void close() { closed = true; }
};
struct LoopWindow { using Impl = LoopImpl; };

struct BroadcastImpl {
	int themes = 0;
	float lastScale = 0.0f;
	void requestTheme(const Mk::wg2::Theme&) { ++themes; }
	void requestRescale(float s) { lastScale = s; }
	void render() {}
	bool shouldClose() const { return true; }
	void close() {}
};
struct BroadcastWindow { using Impl = BroadcastImpl; };

struct MinimalImpl {
	void render() {}
	bool shouldClose() const { return true; }
	void close() {}
};
struct MinimalWindow { using Impl = MinimalImpl; };

inline bool isValidUtf8(const std::string& s) {
	std::size_t i = 0;
	while (i < s.size()) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		std::size_t len = 0;
		if (c < 0x80) len = 1;
		else if ((c >> 5) == 0x06) len = 2;
		else if ((c >> 4) == 0x0E) len = 3;
		else if ((c >> 3) == 0x1E) len = 4;
		else return false;
		if (i + len > s.size()) return false;
		for (std::size_t k = 1; k < len; ++k) {
			if ((static_cast<unsigned char>(s[i + k]) >> 6) != 0x02) return false;
		}
		i += len;
	}
	return true;
}

} // namespace wg2test
