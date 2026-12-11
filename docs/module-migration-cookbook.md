# 模块化迁移手册（工作文档）

本文件记录把 `imgui_mk/include` 下的头文件迁移为 C++23 命名模块时的约定。
方案来源：`docs/imgui-header-refactor.md`；落地结构：`imgui_mk/modules/` + `imgui_mk/src/`。

## 1. 目录与目标

```
imgui_mk/modules/mkui.cppm                  export module mkui;（主接口，重导出全部分区）
imgui_mk/modules/types.cppm                 mkui:types     纯值类型（不依赖后端）
imgui_mk/modules/backend.cppm               mkui:backend   后端接口层（框架类型入/出，非公开语义）
imgui_mk/modules/style.cppm                 mkui:style     主题/字体/纹理/颜色
imgui_mk/modules/widget.cppm                mkui:widget    控件协议、drawWidget/layout、画布、度量
imgui_mk/modules/layout.cppm                mkui:layout    静态容器、动态容器、树/挂载、原生作用域容器
imgui_mk/modules/controls_atoms.cppm        mkui:controls_atoms
imgui_mk/modules/controls_input.cppm        mkui:controls_input
imgui_mk/modules/controls_display.cppm      mkui:controls_display
imgui_mk/modules/controls_container.cppm    mkui:controls_container
imgui_mk/modules/controls_composite.cppm    mkui:controls_composite
imgui_mk/modules/controls_dock.cppm         mkui:controls_dock
imgui_mk/modules/events.cppm                mkui:events    事件总线
imgui_mk/modules/window.cppm                mkui:window    window / MainWindow / 引擎 / UiContext
imgui_mk/modules/util.cppm                  mkui:util      i18n / motion / platform / mk::string
imgui_mk/src/*.cpp                          实现单元（module mkui; + 全局模块片段包含 imgui.h 等）
```

**硬约束**：`modules/*.cppm` 里不允许出现任何第三方头（ImGui/GLFW/GLAD/Windows SDK），
也不允许出现任何 `Im*` 类型名或 `ImGui::` 调用。需要原生能力时一律走 `backend::`。
CMake 的模块可见性检查会拦住「公开模块导入私有模块」，公开分区之间可以互相 import。

## 2. 文件骨架

接口分区（新文件）：

```cpp
export module mkui:controls_atoms;
import std;
import :types;
import :backend;
import :style;
import :widget;

export namespace Mk::wg2 {
// 公开类型/模板/函数
} // namespace Mk::wg2
```

需要「非导出辅助函数」时（模板实例化时仍可解析）：

```cpp
export module mkui:controls_atoms;
import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2::detail {          // 不在 export 声明里 → 不导出、但模板可见
int atomHelper(int);
}

export namespace Mk::wg2 { /* ... */ }
```

实现单元（新 `src/xxx.cpp`）：

```cpp
module;
#include <imgui.h>
#include <imgui_internal.h>          // 仅在确需内部 API 时

module mkui;
import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2::detail {
int atomHelper(int v) { /* 可直接调 ImGui::* */ }
}
```

## 3. 类型映射（公开接口一律用右侧）

| 旧（头文件里） | 新（框架类型） |
|---|---|
| `ImVec2` | `Mk::wg2::Vec2` |
| `ImVec4` | `Mk::wg2::Vec4` |
| `ImU32` | `Mk::wg2::Color32`（`std::uint32_t`） |
| `ImWchar` | `Mk::wg2::Glyph`（`std::uint16_t`） |
| `ImGuiID` / `ImGuiSelectionUserData` | `std::uint64_t` / `std::int64_t` |
| `ImFont*`、`ImFont**` | `FontHandle`（`.native` 为 void*） |
| `ImTextureID`、`ImTextureRef` | `TextureHandle`（`.id` 为 uintptr） |
| `ImDrawList*` | `Canvas`（`Canvas::window()`）或 `backend::NativeDrawList` |
| `ImGuiContext*` | `NativeContextHandle`（仅在实现单元/测试适配层传递） |
| `GLFWwindow*` | 不出现在公开接口；实现单元内部使用 |
| `ImGuiKey` | `Key`（`Key::PageDown` …） |
| `ImGuiCol` | `ColorSlot`（`ColorSlot::Text` …） |
| `ImGuiStyleVar` | `StyleVar`（float 用 `backend::PushStyleVarFloat`，Vec2 用 `PushStyleVarVec2`） |
| `ImGuiCond` | `Cond` |
| `ImGuiDir` | `Dir` |
| `ImGuiMouseButton` | `MouseButton` |
| `ImGuiMouseCursor` | `Cursor` |
| `ImGuiDataType` | `ScalarDataType` |
| `ImGuiInputTextCallbackData*` | `TextEditData*`（只在一帧回调期间有效） |
| `ImGuiTableSortSpecs*` | `backend::TableGetSortState() → SortState` |
| `ImGuiListClipper` | `ListClipper`（成员函数同名） |
| `ImGuiMultiSelectIO*`、`ImGuiSelectionBasicStorage` | `MultiSelectModel`（`begin/item/end/contains/setSelected`） |
| `ImGuiTextFilter` | `SearchFilter` |
| `ImGuiPayload*` | `DragDropPayload`（值类型，`operator bool`） |

标志位（`*Flags` 都是 `std::uint32_t` 别名，常量在命名空间里）：

| 旧 | 新 |
|---|---|
| `ImGuiWindowFlags_X` | `winflags::X`，类型 `WindowFlags` |
| `ImGuiChildFlags_X` | `childflags::X`，类型 `ChildFlags` |
| `ImGuiTabBarFlags_X` | `tabbarflags::X` |
| `ImGuiTabItemFlags_X` | `tabitemflags::X` |
| `ImGuiTableFlags_X` | `tableflags::X` |
| `ImGuiTableColumnFlags_X` | `tablecolflags::X` |
| `ImGuiTreeNodeFlags_X` | `treeflags::X` |
| `ImGuiSelectableFlags_X` | `selectableflags::X` |
| `ImGuiComboFlags_X` | `comboflags::X` |
| `ImGuiPopupFlags_X` | `popupflags::X` |
| `ImGuiColorEditFlags_X` | `coloreditflags::X` |
| `ImGuiInputTextFlags_X` | `inputtextflags::X` |
| `ImGuiSliderFlags_X` | `sliderflags::X` |
| `ImGuiDragDropFlags_X` | `dragdropflags::X` |
| `ImGuiMultiSelectFlags_X` | `multiselectflags::X` |
| `ImGuiHoveredFlags_X` | `hoveredflags::X` |
| `ImGuiButtonFlags_X` | `buttonflags::X` |
| `ImGuiInputTextFlags (类型)` | `InputTextFlags` |

## 4. 调用映射

| 旧写法 | 新写法 |
|---|---|
| `ImGui::Foo(a, b)` | `backend::Foo(a, b)`（同名入口，签名已框架化，见 `modules/backend.cppm`） |
| `ImGui::GetStyle().ItemSpacing` | `backend::Style().itemSpacing`（`windowPadding/framePadding/itemInnerSpacing/alpha/frameRounding/childRounding/scrollbarSize/grabMinSize`） |
| `ImGui::GetIO().KeyCtrl` 等 | `backend::IO().keyCtrl / .keyShift / .keyAlt / .mousePos / .mouseDelta / .deltaTime / .framerate / .mouseWheel / .displaySize / .wantCaptureMouse` |
| `ImGui::GetWindowDrawList()->AddRectFilled(...)` | `backend::DrawRectFilled(backend::WindowDrawList(), a, b, col, rounding)` 或 `Canvas::window().rectFilled(...)` |
| `ImGui::CalcTextSize(s)` | `backend::CalcTextSize(s)`（返回 `Vec2`） |
| `ImGui::PushFont(f, f->LegacySize)` | `backend::PushFont(f)` 或 `FontScope scope(f)` |
| `ImGui::Text("%s", s.c_str())` | `backend::TextUnformatted(s)`；格式化文本用 `std::format` 后 `backend::TextRaw(...)` |
| `ImGui::TextDisabled(...)` / `TextColored` | `backend::TextDisabled(...)` / `backend::TextColored(color, text)` |
| `ImGui::SetTooltip("%.*s", ...)` | `backend::SetTooltip(text)` |
| `ImGui::InvisibleButton(id, size, flags)` | `backend::InvisibleButton(id, size, buttonflags::N)` |
| `ImGui::Combo(...)` | `backend::Combo(...)`（签名同名单的框架化版本） |
| `ImGui::BeginTable(...)` 等 | `backend::BeginTable(...)` |
| `ImGui::TableGetSortSpecs()` | `backend::TableGetSortState()` 返回 `SortState{ dirty, specs[] }` |
| `ImGui::BeginMultiSelect(...)` | `MultiSelectModel::begin()` |
| `ImGui::BeginDisabled(true)` | `backend::BeginDisabled(true)` |
| `ImGui::SetNextWindowSize(size, ImGuiCond_Always)` | `backend::SetNextWindowSize(size, Cond::Always)` |
| `ImGui::PushStyleColor(ImGuiCol_Text, c)` | `backend::PushStyleColor(ColorSlot::Text, c)` |
| `ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, v)` | `backend::PushStyleVarFloat(StyleVar::FrameRounding, v)` |
| `ImGui::PushID(...)` / `PopID()` | `backend::PushID(...)` / `backend::PopID()` |
| `ImGui::GetMainViewport()->Pos/Size` | `backend::MainViewportPos()` / `MainViewportSize()` |
| `ImGui::IsMouseHoveringRect(a, b)` | `backend::IsMouseHoveringRect(a, b)` |

其余 `ImGui::` 名字在 `backend.cppm` 里能找到对应声明（同名、参数框架类型）。
如果确实缺一个入口：在本分区的**非导出** `namespace Mk::wg2::detail` 里声明，
在自己的 `src/<分区>_impl.cpp`（`module mkui;` + 全局模块片段 include imgui.h）里实现。

## 5. 迁移规则

1. 头文件 `#pragma once`、所有 `#include` 删除；等价能力来自 `import std;` 与分区 import。
2. 原有的 `namespace Mk::wg2 { ... }` 改为 `export namespace Mk::wg2 { ... }`；
   嵌套写法 `namespace Mk { namespace wg2 {...} }` 展平为 `export namespace Mk::wg2`。
3. 保留原有注释、结构、逻辑与性能特征（度量缓存、迟销毁、幂等挂载等行为不得改变）。
4. 公开签名里不能出现任何原生类型；内部成员若需要原生状态，用前面表格的句柄类型或 opaque pimpl。
5. 头文件里的 `inline` 函数可以继续内联实现（调用 `backend::` 函数即可）；需要 ImGui 的直接实现时放到实现单元。
6. `static` 局部变量、`thread_local`、计数器等保留原语义（模块接口里的 inline 函数只有一份实例）。
7. 宏（`FLT_MAX`、`EXIT_FAILURE` 等）不可用：改用 `std::numeric_limits<float>::max()`、
   `std::exit(std::exit_value)` 或字面量；确需宏时在实现单元的全局模块片段里 include 对应 C 头。
8. 字符串参数用 `std::string_view`；需要空终止的场景在实现单元里 `std::string copy(s)`。
9. 容器/控件模板保持原模板参数与 `at<>` 路径访问接口不变。
10. 不要修改 `types.cppm` / `backend.cppm` / `widget.cppm` / `style.cppm`（由 lead 维护）；
    需要新类型时在本分区内定义（或向 lead 报告）。

## 6. 参考样例（atoms）

```cpp
export namespace Mk::wg2 {
template<FixedString Id>
struct Label {
	static constexpr auto id = Id;
	std::string text;
	std::function<std::string()> textFn;
	std::optional<ColorSlot> textColor;

	Size hint(const Size&) const {
		if (textFn) { const std::string shown = textFn(); const Vec2 s = detail::cachedTextSize(shown); return Size{s.x, s.y}; }
		const Vec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (textFn) text = textFn();
		std::optional<FontScope> font;                       // 需要时
		if (textColor) backend::PushStyleColor(*textColor, backend::GetStyleColorVec4(*textColor));
		if (r.w > 0.0f && detail::cachedTextSize(text).x > r.w) backend::TextUnformatted(detail::ellipsize(text, r.w));
		else backend::TextUnformatted(text);
		if (textColor) backend::PopStyleColor();
	}
	std::uint64_t cacheSignature() const {
		if (textFn) return 0;
		return detail::hashText(text) ^ (static_cast<std::uint64_t>(textColor ? static_cast<int>(*textColor) + 1 : 0) * 2654435761ull);
	}
	ChromeSlot chromeSlot{};
};
}
```

注意：`backend::GetStyleColorVec4(slot)` 返回 `Vec4`；`Color32` 与 `Vec4` 互转用
`color(...)` / `toVec4(...)`（`mkui:style` 提供）。

## 7. 验收

- `modules/*.cppm` 中 `grep Im` 不应命中任何 `ImVec2/ImGui::/ImGuiXxx`（注释里的历史说明可保留）。
- 迁移完成后由 lead 统一编译 `imgui_mk` 目标，并跑 \`ctest\`。
