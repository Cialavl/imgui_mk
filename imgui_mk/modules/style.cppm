export module mkui:style;
import std;
import :types;
import :backend;

// Mk::wg2 主题 / 字体 / 纹理：公开值类型 + 后端操作声明。
// 实现位于 src/style.cpp、src/fonts.cpp、src/texture.cpp（使用内部渲染类型）。

export namespace Mk::wg2 {

// ============ Theme：纯值 ============

struct Theme {
	// —— 颜色 ——
	Vec4 windowBg{0.075f, 0.082f, 0.094f, 1.00f};
	Vec4 childBg{0.098f, 0.106f, 0.120f, 1.00f};
	Vec4 popupBg{0.114f, 0.125f, 0.144f, 1.00f};
	Vec4 frameBg{0.137f, 0.149f, 0.169f, 1.00f};
	Vec4 frameBgHover{0.173f, 0.188f, 0.212f, 1.00f};
	Vec4 frameBgActive{0.204f, 0.223f, 0.251f, 1.00f};
	Vec4 text{0.906f, 0.922f, 0.945f, 1.00f};
	Vec4 textDisabled{0.529f, 0.553f, 0.596f, 1.00f};
	Vec4 button{0.157f, 0.173f, 0.196f, 1.00f};
	Vec4 buttonHovered{0.196f, 0.216f, 0.247f, 1.00f};
	Vec4 buttonActive{0.235f, 0.259f, 0.294f, 1.00f};
	Vec4 header{0.125f, 0.141f, 0.165f, 1.00f};
	Vec4 headerHovered{0.165f, 0.184f, 0.212f, 1.00f};
	Vec4 headerActive{0.196f, 0.216f, 0.247f, 1.00f};
	Vec4 accent{0.298f, 0.561f, 0.980f, 1.00f};
	Vec4 accentHover{0.380f, 0.643f, 1.00f, 1.00f};
	Vec4 accentActive{0.243f, 0.478f, 0.902f, 1.00f};
	Vec4 textLink{0.298f, 0.561f, 0.980f, 1.00f};
	Vec4 border{0.235f, 0.255f, 0.294f, 0.65f};

	// —— 几何 ——
	float rounding = 8.0f;
	float frameRounding = 6.0f;
	float windowPadding = -1.0f;
	float framePaddingX = -1.0f;
	float framePaddingY = -1.0f;
	float itemSpacingX = -1.0f;
	float itemSpacingY = -1.0f;
	float indentWidth = -1.0f;
	float fontSize = 18.0f;
	float density = 1.0f;

	// —— 语义色 ——
	Vec4 danger{0.86f, 0.32f, 0.32f, 1.00f};
	Vec4 warning{0.95f, 0.68f, 0.25f, 1.00f};
	Vec4 success{0.35f, 0.75f, 0.45f, 1.00f};

	bool operator==(const Theme&) const = default;
	static Theme dark() { return Theme{}; }

	static Theme light() {
		Theme t;
		t.windowBg      = Vec4(0.95f, 0.95f, 0.95f, 1.00f);
		t.childBg       = Vec4(0.90f, 0.90f, 0.91f, 1.00f);
		t.popupBg       = Vec4(0.97f, 0.97f, 0.97f, 1.00f);
		t.frameBg       = Vec4(0.88f, 0.88f, 0.90f, 1.00f);
		t.frameBgHover  = Vec4(0.82f, 0.82f, 0.85f, 1.00f);
		t.frameBgActive = Vec4(0.78f, 0.78f, 0.82f, 1.00f);
		t.text          = Vec4(0.13f, 0.13f, 0.15f, 1.00f);
		t.textDisabled  = Vec4(0.55f, 0.55f, 0.58f, 1.00f);
		t.button        = Vec4(0.84f, 0.85f, 0.88f, 1.00f);
		t.buttonHovered = Vec4(0.78f, 0.80f, 0.84f, 1.00f);
		t.buttonActive  = Vec4(0.73f, 0.76f, 0.81f, 1.00f);
		t.header        = Vec4(0.82f, 0.85f, 0.91f, 1.00f);
		t.headerHovered = Vec4(0.76f, 0.80f, 0.88f, 1.00f);
		t.headerActive  = Vec4(0.72f, 0.77f, 0.86f, 1.00f);
		t.accent        = Vec4(0.16f, 0.47f, 0.89f, 1.00f);
		t.accentHover   = Vec4(0.22f, 0.55f, 0.96f, 1.00f);
		t.accentActive  = Vec4(0.13f, 0.40f, 0.80f, 1.00f);
		t.border        = Vec4(0.60f, 0.60f, 0.64f, 0.50f);
		return t;
	}

	Theme withAccent(Vec4 c) const {
		Theme t = *this;
		t.accent = c;
		t.accentHover = Vec4(c.x * 1.12f, c.y * 1.12f, c.z * 1.12f, c.w);
		t.accentActive = Vec4(c.x * 0.88f, c.y * 0.88f, c.z * 0.88f, c.w);
		return t;
	}
	Theme withRounding(float r) const { Theme t = *this; t.rounding = r; t.frameRounding = r * 0.66f; return t; }
	Theme withWindowPadding(float p) const { Theme t = *this; t.windowPadding = p; return t; }
	Theme withItemSpacing(float x, float y) const { Theme t = *this; t.itemSpacingX = x; t.itemSpacingY = y; return t; }
	Theme withFontSize(float s) const { Theme t = *this; t.fontSize = s; return t; }
	Theme withDensity(float d) const { Theme t = *this; t.density = d > 0.0f ? d : 1.0f; return t; }

	struct Tokens {
		Vec4 bg;
		Vec4 surface;
		Vec4 border;
		Vec4 text;
		Vec4 textMuted;
		Vec4 accent;
		Vec4 danger;
		Vec4 warning;
		Vec4 success;
	};
	Tokens tokens() const {
		return Tokens{windowBg, childBg, border, text, textDisabled, accent, danger, warning, success};
	}
	Theme withPalette(const Tokens& colors) const {
		Theme t = colors.accent == accent ? *this : withAccent(colors.accent);
		t.windowBg = colors.bg;
		t.childBg = colors.surface;
		t.border = colors.border;
		t.text = colors.text;
		t.textDisabled = colors.textMuted;
		t.danger = colors.danger;
		t.warning = colors.warning;
		t.success = colors.success;
		return t;
	}
};

// 应用主题到当前绘制上下文（窗口实现负责切到自己的上下文）
void applyTheme(const Theme& theme);

namespace detail {
// 窗口实现使用：把主题应用到指定原生上下文（原生上下文由窗口实现持有）
void applyThemeToContext(NativeContextHandle ctx, const Theme& theme);
std::vector<Glyph> buildGlyphRanges(std::span<const Glyph> extra);
void pushTheme(const Theme& theme);
void popTheme();
} // namespace detail

const Theme& defaultTheme();
void setDefaultTheme(const Theme& theme);

float dpiScale();
Theme scaledForMonitor(const Theme& theme);

// ============ 字体 ============

enum class FontRole { Ui, Mono };

struct FontSource {
	std::filesystem::path path;
	std::uint32_t faceIndex = 0;   // TTC/OTC 中的字体索引，从 0 开始
};

FontHandle defaultFont();
FontHandle monoFont();
void setMonoFontProvider(std::function<FontHandle()> fn);
void clearFonts();
void clearMonoFontProvider(NativeContextHandle ctx);
void setExtraGlyphs(std::span<const Glyph> ranges);
const std::vector<Glyph>& fontGlyphRanges();

// 字体作用域：构造压栈、析构弹栈
struct FontScope {
	bool pushed = false;
	explicit FontScope(FontHandle font);
	~FontScope();
	FontScope(const FontScope&) = delete;
	FontScope& operator=(const FontScope&) = delete;
};

// ============ 纹理 ============

TextureHandle loadTextureRGBA(std::span<const std::uint8_t> pixels, int width, int height);
void deleteTexture(TextureHandle texture);
TextureHandle defaultTexture();
void setDefaultTexture(TextureHandle texture);
void releaseDefaultTexture(NativeContextHandle ctx);
TextureHandle textureOr(TextureHandle texture);
void clearTextures();

// ============ 颜色工具 ============

Color32 color(const Vec4& c);
Color32 color(const Vec4& c, float alpha);
Color32 color(ColorSlot slot);
Color32 color(ColorSlot slot, float alpha);
Vec4 toVec4(Color32 c);
Color32 withAlpha(Color32 c, float alpha);
Color32 mix(Color32 a, Color32 b, float t);

} // namespace Mk::wg2
