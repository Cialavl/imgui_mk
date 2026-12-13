export module mkui:backend;
import std;
import :types;

// Mk::wg2::backend —— 唯一允许接触原生渲染后端的接口层。
//
// 本分区只声明「框架类型入/框架类型出」的操作；实现位于 src/backend_*.cpp
// （实现单元在全局模块片段里包含 imgui.h / SDL3 / Vulkan）。
// 公开模块的文件集因此不需要任何第三方头文件，消费方 SDK 只发布模块源码。

export namespace Mk::wg2::backend {

using NativeDrawList = void*;

// ============ 上下文 / 帧 / 时间 ============

NativeContextHandle GetCurrentContext();
void SetCurrentContext(NativeContextHandle ctx);
bool HasCurrentContext();

void NewFrame();
void Render();
NativeContextHandle CreateContext();
void DestroyContext(NativeContextHandle ctx);

double GetTime();
unsigned int GetFrameCount();

struct IoSnapshot {
	Vec2 displaySize{};
	Vec2 mousePos{};
	Vec2 mouseDelta{};
	float deltaTime = 0.0f;
	float framerate = 0.0f;
	float mouseWheel = 0.0f;
	bool keyCtrl = false;
	bool keyShift = false;
	bool keyAlt = false;
	bool wantCaptureMouse = false;
};
IoSnapshot IO();

struct StyleSnapshot {
	Vec2 itemSpacing{};
	Vec2 windowPadding{};
	Vec2 framePadding{};
	Vec2 itemInnerSpacing{};
	Vec2 cellPadding{};
	float alpha = 1.0f;
	float frameRounding = 0.0f;
	float childRounding = 0.0f;
	float scrollbarSize = 0.0f;
	float grabMinSize = 0.0f;
};
StyleSnapshot Style();

float GetFontSize();
FontHandle GetFont();
FontHandle DefaultFont();
float GetTextLineHeight();
float GetTextLineHeightWithSpacing();
float GetFrameHeight();
float GetTreeNodeToLabelSpacing();
Vec2 CalcTextSize(std::string_view text, float wrapWidth = -1.0f);
Vec2 CalcTextSizeAt(float size, std::string_view text);

// ============ 输入 ============

Vec2 GetMousePos();
bool IsKeyPressed(Key key, bool repeat = true);
int KeyNativeCode(Key key);
int ModifierNativeCode(Modifier modifier);
bool IsMouseDown(MouseButton button = MouseButton::Left);
bool IsMouseClicked(MouseButton button = MouseButton::Left);
bool IsMouseDoubleClicked(MouseButton button = MouseButton::Left);
bool IsMouseHoveringRect(Vec2 rectMin, Vec2 rectMax);
bool IsAnyItemHovered();
void SetMouseCursor(Cursor cursor);

// ============ 剪贴板 ============

void SetClipboardText(std::string_view text);
std::string GetClipboardText();

// ============ 光标 / 区域 / 窗口辅助 ============

Vec2 GetCursorPos();
void SetCursorPos(Vec2 pos);
void SetCursorPosX(float x);
void SetCursorPosY(float y);
Vec2 GetCursorScreenPos();
void SetCursorScreenPos(Vec2 pos);
Vec2 GetContentRegionAvail();
Vec2 GetWindowContentRegionMin();
Vec2 GetWindowContentRegionMax();
float GetWindowHeight();
Vec2 GetWindowPos();
Vec2 MainViewportPos();
Vec2 MainViewportSize();
bool IsWindowAppearing();
bool IsWindowHovered(HoveredFlags flags = 0);
float GetScrollY();
float GetScrollMaxY();
void SetScrollY(float y);
void SetScrollHereY(float centerRatio = 0.5f);

void SetNextWindowSize(Vec2 size, Cond cond);
void SetNextWindowPos(Vec2 pos, Cond cond = Cond::Appearing);
void SetWindowSize(Vec2 size);
void SetWindowPos(Vec2 pos);

// ============ ID / item 状态 ============

void PushID(std::string_view id);
void PushID(const void* ptr);
void PushID(int intId);
void PopID();
std::uint64_t GetID(std::string_view id);
std::uint64_t GetItemID();

struct ItemSnapshot {
	bool hovered = false;
	bool active = false;
	bool edited = false;
	bool activated = false;
	bool deactivated = false;
	bool deactivatedAfterEdit = false;
	bool visible = false;
	bool toggledOpen = false;
	bool focused = false;
	std::uint64_t id = 0;
	Vec2 rectMin{};
	Vec2 rectMax{};
};
ItemSnapshot ItemStateSnapshot();

bool IsItemHovered(HoveredFlags flags = 0);
bool IsItemActive();
bool IsItemEdited();
bool IsItemActivated();
bool IsItemDeactivated();
bool IsItemDeactivatedAfterEdit();
bool IsItemVisible();
bool IsItemToggledOpen();
bool IsItemFocused();
bool IsItemClicked(MouseButton button = MouseButton::Left);

void SetItemDefaultFocus();
void SetKeyboardFocusHere(int offset = 0);
void SetNextItemWidth(float width);
void SetNextItemAllowOverlap();
// 叠放/穿透用的共享 item 标志（只影响命中与交互，不改变外观）
void PushItemFlagAllowOverlap();
void PushItemFlagDisabled();
void PopItemFlag();
// 绘制指针穿透层时隔离 hover 状态：层内提交的 item 照常绘制，
// 但不能覆盖下层已判定的悬停项（装饰层不得抢交互）。
void BeginHoverIsolation();
void EndHoverIsolation();
void SetNextItemSelectionUserData(std::int64_t data);

// ============ 样式栈 ============

void PushStyleColor(ColorSlot slot, Vec4 color);
void PushStyleColor(ColorSlot slot, Color32 color);
void PopStyleColor(int count = 1);
void PushStyleVarFloat(StyleVar var, float value);
void PushStyleVarVec2(StyleVar var, Vec2 value);
void PopStyleVar(int count = 1);

Color32 GetStyleColorU32(ColorSlot slot);
Color32 GetStyleColorU32(ColorSlot slot, float alpha);
Vec4 GetStyleColorVec4(ColorSlot slot);

void PushFont(FontHandle font);
void PopFont();
void PushTextWrapPos(float wrapLocalPosX = 0.0f);
void PopTextWrapPos();
void PushClipRect(Vec2 rectMin, Vec2 rectMax, bool intersectWithCurrentClipRect);
void PopClipRect();

// ============ 绘制（Canvas 后端） ============

Color32 ColorU32(const Vec4& color);
Color32 ColorU32(const Vec4& color, float alpha);
NativeDrawList WindowDrawList();

void DrawRectFilled(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float rounding = 0.0f);
void DrawRect(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float rounding = 0.0f, float thickness = 1.0f);
void DrawLine(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float thickness = 1.0f);
void DrawCircle(NativeDrawList list, Vec2 center, float radius, Color32 color, int segments = 0, float thickness = 1.0f);
void DrawCircleFilled(NativeDrawList list, Vec2 center, float radius, Color32 color, int segments = 0);
void DrawRectFilledMultiColor(NativeDrawList list, Vec2 a, Vec2 b, Color32 ul, Color32 ur, Color32 br, Color32 bl);
void DrawText(NativeDrawList list, Vec2 pos, std::string_view text, Color32 color, float size);
void DrawPathClear(NativeDrawList list);
void DrawPathLineTo(NativeDrawList list, Vec2 p);
void DrawPathStroke(NativeDrawList list, Color32 color, bool closed, float thickness);
void DrawPathFillConvex(NativeDrawList list, Color32 color);
void DrawListPushClipRect(NativeDrawList list, Vec2 rectMin, Vec2 rectMax, bool intersectWithCurrentClipRect);
void DrawListPopClipRect(NativeDrawList list);

// ============ 基础内容 ============

void TextUnformatted(std::string_view text);
void TextUnformattedRange(std::string_view text, std::size_t begin, std::size_t end);
void TextRaw(std::string_view formatted);
void TextColored(Vec4 color, std::string_view text);
void TextDisabled(std::string_view text);
void TextWrapped(std::string_view text);
bool TextLink(std::string_view label);
void TextLinkOpenURL(std::string_view label, std::string_view url);
void Bullet();
void BulletText(std::string_view text);
void Separator();
void SeparatorText(std::string_view text);
void SameLine(float offsetFromStartX = 0.0f, float spacing = -1.0f);
void NewLine();
void Spacing();
void Indent(float width = 0.0f);
void Unindent(float width = 0.0f);
void Dummy(Vec2 size);
void AlignTextToFramePadding();
void SetTooltip(std::string_view text);
bool BeginTooltip();
bool BeginItemTooltip();
void EndTooltip();
void CloseCurrentPopup();

// ============ 原子控件 ============

bool Button(std::string_view label, Vec2 size = {});
bool SmallButton(std::string_view label);
bool ArrowButton(std::string_view id, Dir dir);
bool InvisibleButton(std::string_view id, Vec2 size, ButtonFlags flags = 0);
bool Checkbox(std::string_view label, bool* value);
bool CheckboxFlags(std::string_view label, int* flags, int flagsValue);
bool RadioButton(std::string_view label, bool active);
bool RadioButtonPtr(std::string_view label, bool* value);
bool Selectable(std::string_view label, bool selected, SelectableFlags flags = 0, Vec2 size = {});
bool MenuItem(std::string_view label, std::string_view shortcut, bool selected, bool enabled);
bool CollapsingHeader(std::string_view label, TreeNodeFlags flags = 0);
bool TreeNodeEx(std::string_view label, TreeNodeFlags flags = 0);
void TreePop();
void SetNextItemOpen(bool open, Cond cond = Cond::Always);
bool Combo(std::string_view label, int* currentItem, const char* const items[], int itemsCount, int popupMaxHeightInItems = -1);
bool BeginCombo(std::string_view label, std::string_view previewValue, ComboFlags flags = 0);
void EndCombo();
bool BeginListBox(std::string_view label, Vec2 size);
void EndListBox();
void ProgressBar(float fraction, Vec2 size, std::string_view overlay);
void PlotLines(std::string_view label, const float* values, int valuesCount, int valuesOffset,
	std::string_view overlay, float scaleMin, float scaleMax, Vec2 graphSize, int stride);
void PlotHistogram(std::string_view label, const float* values, int valuesCount, int valuesOffset,
	std::string_view overlay, float scaleMin, float scaleMax, Vec2 graphSize, int stride);

void Image(TextureHandle texture, Vec2 size, Vec2 uv0, Vec2 uv1, Vec4 tintColor, Vec4 borderColor);
bool ImageButton(std::string_view id, TextureHandle texture, Vec2 size, Vec2 uv0, Vec2 uv1,
	Vec4 backgroundColor, Vec4 tintColor);

bool ColorButton(std::string_view descId, Vec4 color, ColorEditFlags flags = 0, Vec2 size = {});
bool ColorEdit4(std::string_view label, float color[4], ColorEditFlags flags = 0);
bool ColorPicker4(std::string_view label, float color[4], ColorEditFlags flags = 0);
void SetColorEditOptions(ColorEditFlags flags);

// ============ 原生作用域（Begin/End 配对） ============

void BeginDisabled(bool disabled);
void EndDisabled();
void BeginGroup();
void EndGroup();
bool BeginChild(std::string_view id, Vec2 size, ChildFlags childFlags, WindowFlags windowFlags);
void EndChild();
bool BeginTabBar(std::string_view id, TabBarFlags flags);
void EndTabBar();
bool BeginTabItem(std::string_view label, TabItemFlags flags);
void EndTabItem();
void SetTabItemClosed(std::string_view tabOrDockedWindowLabel);
bool BeginMenu(std::string_view label);
void EndMenu();
bool BeginMenuBar();
void EndMenuBar();
bool BeginMainMenuBar();
void EndMainMenuBar();
bool BeginPopup(std::string_view id, PopupFlags flags = 0);
bool BeginPopupModal(std::string_view id, bool* open, PopupFlags flags = 0);
bool BeginPopupContextItem(std::string_view id, PopupFlags flags);
bool BeginPopupContextWindow(std::string_view id, PopupFlags flags);
bool BeginPopupContextVoid(std::string_view id, PopupFlags flags);
void OpenPopup(std::string_view id, PopupFlags flags = 0);
void EndPopup();

// ============ 表格 ============

bool BeginTable(std::string_view id, int columns, TableFlags flags, Vec2 outerSize);
void EndTable();
void TableNextRow();
bool TableNextColumn();
bool TableSetColumnIndex(int column);
void TableSetupColumn(std::string_view label, TableColumnFlags flags, float widthOrWeight, std::uint64_t userId);
void TableSetupScrollFreeze(int columns, int rows);
void TableHeadersRow();
void TableAngledHeadersRow();
void TableSetColumnEnabled(int column, bool enabled);
SortState TableGetSortState();

// ============ 拖放 ============

bool BeginDragDropSource(DragDropFlags flags = 0);
bool SetDragDropPayload(std::string_view type, const void* data, std::size_t size, Cond cond = Cond::Always);
void EndDragDropSource();
bool BeginDragDropTarget();
DragDropPayload AcceptDragDropPayload(std::string_view type, DragDropFlags flags = 0);
void EndDragDropTarget();

// ============ 多选 ============

MultiSelectIo BeginMultiSelect(MultiSelectFlags flags, int selectionSize, int itemsCount);
void EndMultiSelect();
void SetNextItemSelectionUserData(std::int64_t data);

// ============ 输入框 / 标量 / 滑块 ============
// 回调返回 0 表示未处理；有效数据只在回调期间可见。

using TextEditCallback = int (*)(TextEditData* data, void* userData);

bool InputText(std::string_view label, char* buf, std::size_t bufSize, InputTextFlags flags,
	TextEditCallback callback, void* userData);
bool InputTextWithHint(std::string_view label, std::string_view hint, char* buf, std::size_t bufSize,
	InputTextFlags flags, TextEditCallback callback, void* userData);
bool InputTextMultiline(std::string_view label, char* buf, std::size_t bufSize, Vec2 size,
	InputTextFlags flags, TextEditCallback callback, void* userData);
// 仅接受与实参匹配的单值格式。返回原借用串，nullptr 让原生控件采用默认格式。
const char* NumericFormat(ScalarDataType type, const char* format);
bool InputScalar(std::string_view label, ScalarDataType dataType, void* data,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags);
bool InputScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags);
bool SliderScalar(std::string_view label, ScalarDataType dataType, void* data, const void* min, const void* max,
	const char* format, SliderFlags flags);
bool SliderScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* min, const void* max, const char* format, SliderFlags flags);
bool VSliderScalar(std::string_view label, Vec2 size, ScalarDataType dataType, void* data,
	const void* min, const void* max, const char* format, SliderFlags flags);
bool SliderAngle(std::string_view label, float* valueRad, float degMin, float degMax,
	const char* format, SliderFlags flags);
bool DragScalar(std::string_view label, ScalarDataType dataType, void* data, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags);
bool DragScalarN(std::string_view label, ScalarDataType dataType, void* data, int components, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags);
bool DragFloatRange2(std::string_view label, float* currentMin, float* currentMax, float speed,
	float min, float max, const char* format, const char* formatMax, SliderFlags flags);
bool DragIntRange2(std::string_view label, int* currentMin, int* currentMax, float speed,
	int min, int max, const char* format, const char* formatMax, SliderFlags flags);

// ============ 引擎（窗口循环） ============

bool AcquireWindowBackend();
void ReleaseWindowBackend(bool creationFailed = false);
bool PostEmptyEvent() noexcept;
void PollEvents();
void WaitEventsTimeout(double seconds);
void SleepSeconds(double seconds);
double Now();

} // namespace Mk::wg2::backend
