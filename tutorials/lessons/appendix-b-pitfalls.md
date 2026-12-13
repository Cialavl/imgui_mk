# 附录 B：常见陷阱 FAQ（mkui 开发踩坑实录）

本附录收录 mkui 库开发过程中**真实发生并修复**的问题——每条都是一段可复现的历史。
读它等于少走我们走过的弯路。排查问题的第一站是先跑 `tutorial99`
（模块 `mkui_tutorial.lesson99` 的诊断面板），再看本附录。

## 1. 多窗口输入串到另一个窗口

SDL 按原生窗口路由输入，内嵌面板使用宿主上下文。检查当前焦点、模态子树和逻辑窗口的 `parentId()`。同一面板浮动后会得到新的原生句柄。跨帧定位请使用 `WindowId`。

## 2. 回调内关闭窗口

在回调中使用 `requestClose()`。拒绝关闭或仅隐藏由 `onCloseRequest` 决定。确认关闭后，旧句柄失效，借用资源会在控件解绑阶段清空。需要读取最终状态时在构造函数登记 `onClosing`。

## 3. 菜单栏与宿主内容重叠

**症状**：顶部菜单栏压住下方 UI 约一个菜单条高度。

**根因**：`BeginMainMenuBar` 是浮在视口顶部的**独立窗口**，不占宿主
布局空间——宿主内容从顶部排起，与菜单栏重叠。

**修复**：`MenuBar` 控件在 `EndMainMenuBar` 后把宿主光标下移
`GetFrameHeight()`（内建处理，见 `imgui_mk/modules/controls_composite.cppm`）；
约定：菜单栏放窗口顶部独立布局（树里放一个 `MenuBar`，下面接内容容器）。

## 4. 字号比例/DPI 下 fixed 尺寸失调（em 记账错位）

**症状**：`rescale(27)` 后 stretch 格越界、右端被裁。

**根因**：旧版分格容器的 `fixedSum` 用**设计值**记账，`drawCell`
渲染时再乘 em 因子——字号 >18 时账目错位，stretch 超发。

**修复**：约束/收缩/em 全在布局求解器里算好（`layout.cppm` 的
`solveRow`/`makeLayoutItem`），子格只接收实际像素，账目同源；
旧 `test20` 的断言演化为当前 `wg2_layout_*` 用例里的
`fixed+stretch+gap == avail`，锁死该行为。

## 5. 侧边栏吃半屏（fixed 不可收缩）

**症状**：窗口拖窄时固定侧栏占比越来越大，最多吃掉 50%+。

**修复**：flexbox 式三层约束 `.min(px).atMost(f)`——min 管文字底线、
preferred 管比例、atMost 管礼让；空间不足按 shrink 系数向 min 收缩
（第 07 课）。对应到公开接口就是 `SizeOverrides` 的
`minW/minH`、`prefW/prefH`、`maxW/maxH`（含 `*Em` 变体）。
CSS 同语义：min-width 优先于 max-width。

## 6. 字体重装与动态图集（ImGui 1.92）

**症状（1.91 遗留）**：`rescale` 第二次重烘焙时 ImGui 断言
`cfg.DstFont && (!cfg.DstFont->IsLoaded() || ...)`。根因是
`io.Fonts->ClearFonts()` 只清字体列表、**ConfigData 残留**，重复 `AddFont*` 触发断言。

**1.92 起**：字体图集是动态的——按请求字号即时栅格化，窗口生命周期内只需要
`AddFont*` 一次；换字号只改 `style.FontScaleMain`（见
`imgui_mk/modules/window.cppm` 与 `imgui_mk/src/window_impl.cpp` 的
`applyFontSize`），不重建图集、不拉伸位图，任意比例都清晰。只有「换装入链 /
增删辅助字体」才走 `loadFontSet()`（`ClearFonts()` + 重新 Add）。

**顺带**：1.92 移除了 `SetCursorPos()` 隐式扩展父边界的行为并会在窗口结束时报断言，
纯自绘控件（不提交 item）要靠 `detail::settleCursorBounds()` 补边界
（见 `imgui_mk/modules/widget.cppm`）。

## 7. 渲染中立即毁纹理 → 本帧悬垂

在 UI 回调中更改字号或替换纹理时，当前帧可能仍在使用旧版本。Vulkan 渲染线程通过帧快照持有相应资源，直到提交完成。

**修复**：`rescale` 改为**请求制**——`window::rescale()` 只置标志，
渲染顶部（NewFrame 前）统一执行（`m_PendingRescale`）。公共 API 仍是
`rescale()`，语义"下一帧生效"；实现单元在 `src/window_impl.cpp`。

## 8. mk_string 的连环 bug（顺带体检的教训）

**症状/根因**（重写前）：`sizeof(指针)` 当容量判断（恒 8）、
`snprintf(buf, N, str)` 把内容当格式串（%s/%n 即 UB）、移动构造只搬
`string_view`（悬垂且没拷字符）、跨容量按对方缓冲区容量误判。

**修复**：不变量重构 `m_Buf[N]+m_Size`（恒 NUL 结尾）、memcpy 语义、
`clampedLen` 限长扫描、模板跨容量拷贝。**教训**：字符串类优先
`std::string`/`std::array<char,N>`；自造轮子前先做 code review。
现在 `mk::string<N>` 在 `imgui_mk/modules/util.cppm`（`mkui:util`）。

## 9. 变量名遮蔽控件类型

**症状**：`Mk::wg2::Button button;` 后出现"非类型模板参数"等诡异报错。

**根因**：局部变量/参数名与控件类型同名（如 `Label label;` 中
`Label` 被变量遮蔽，后续 `Mk::wg2::Label` 仍是类型但裸 `Label`
指变量），模板实参解析错乱。

**修复**：变量用语义名（`lbl`/`btn`/`slideV`），或写全限定
`Mk::wg2::Label`。自定义控件的模板参数也别叫 `Id`，否则会遮蔽
全局的 `Id("...")` 帮助函数（见第 12 课 `BadgeRow` 用 `WId`）。

## 10. 临时 span / 临时视图悬垂

**症状**：给 `TextTable` 传临时 headers / 临时 span，偶发花屏/乱码。

**根因**：init-list 构造的临时数组/临时 span 在调用结束即悬垂。
重构后 `TextTable` 的 headers 是 `const char* const*`，同样要求数组本身
长期存活（第 06 课「表格类」）。

**修复**：items/headers 用 static 或长期存活数组；`setExtraGlyphs`
接收 `std::span<const Glyph>`，同样不能传临时 span。教训：**凡是控件
"持有指针/引用"的参数，调用方负责存活期**——这是贯穿 mkui 的
统一契约。

## 11. Popup 与 Modal 的独占语义

**症状**：普通弹窗与模态弹窗同时打开，普通弹窗消失。

**根因**：ImGui 模态独占——打开模态会强制关闭已打开的其他
弹窗（`wg2_popup_tab_test.cpp` 用帧计数固化了该行为：普通弹窗
60 帧后被模态顶掉）。

**教训**：模态与普通弹窗不要设计成"同时常驻"；`Popup::open` 与
`PopupModal::open` 都是"请求打开"的 bool 值，绘制时消费并清回 false，
重复置 true 不会产生嵌套弹窗。

## 12. 立即模式的"想当然"

- **每帧回调不是事件处理**：所有代码每帧执行，重活放线程（第 02 课）；
- **状态不自动保留**：控件无记忆，状态全在绑定变量里（第 02 课）；
- **文本不是"更新"而是"重画"**：改控件数据成员（`Label::text`、
  `LabelText::value`）下一帧自然生效，没有"推送"心智；
- **valueFn 每帧都会调用**：在 `valueFn` 里做重活等于每帧做一次；
- **不要在绘制回调里改正在遍历的容器**：动态容器用 pending/墓碑
  （第 10 课），静态树改结构要重新组装。

## 通用排查流程

1. 根据[用例索引](../../test/README.md#按改动选择用例)确定涉及的模块和可单独筛选的行为。
2. 对照 [Gallery](../../apps/gallery/README.md) 的对应页面。可通过 `tutorial99` 查看窗口状态、字号、DPI 和帧数。
3. 排查控件生命周期时，确认视图仍有效、借用的对象仍存活。跨窗口或跨线程使用消息发送端。
4. 排查布局时，对照[布局规则](lesson-07-layout.md)逐层比较 `hintOf(...)`、尺寸约束与最终矩形。
5. 排查接口问题时，核对[窗口与视图约定](../../docs/mkui-design.md#api)以及构建时选中的 SDK 目录。
