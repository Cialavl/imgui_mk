module mkui;
import std;
import :types;
import :style;
import :window;
import :engine;

namespace Mk {

namespace {
std::vector<wg2::Glyph> copyGlyphPairs(std::span<const wg2::Glyph> ranges) {
	std::size_t n = 0;
	while (n + 1 < ranges.size() && ranges[n] != 0) n += 2;
	return std::vector<wg2::Glyph>(std::from_range, ranges.first(n));
}
}

EngineCore& engine() {
	static EngineCore core;
	return core;
}

// 全局主题和主窗口共用一份配置。
const wg2::Theme& wg2::defaultTheme() { return engine().mainWindow().defaultTheme(); }
void wg2::setDefaultTheme(const Theme& theme) { engine().mainWindow().setDefaultTheme(theme); }
void wg2::setExtraGlyphs(std::span<const Glyph> ranges) { engine().mainWindow().setExtraGlyphs(ranges); }

WindowCore* MainWindow::getWindow() const { return engine().getWindow(id_); }

wg2::Theme MainWindow::theme() const {
	return palette_ ? theme_.withPalette(*palette_) : theme_;
}

void MainWindow::setDefaultTheme(const wg2::Theme& theme) {
	auto& core = engine();
	core.checkThread();
	theme_ = theme;
	core.appearanceChanged(EngineCore::Change::ThemeAndSize);
}

void MainWindow::setTheme(const wg2::Theme& theme) {
	auto& core = engine();
	core.checkThread();
	theme_ = theme.withFontSize(theme_.fontSize);
	core.appearanceChanged(EngineCore::Change::Theme);
}

void MainWindow::setPalette(const wg2::Theme::Tokens& palette) {
	auto& core = engine();
	core.checkThread();
	palette_ = palette;
	core.appearanceChanged(EngineCore::Change::Palette);
}

void MainWindow::resetPalette() {
	auto& core = engine();
	core.checkThread();
	palette_.reset();
	core.appearanceChanged(EngineCore::Change::Palette);
}

void MainWindow::setExtraGlyphs(std::span<const wg2::Glyph> ranges) {
	auto& core = engine();
	core.checkThread();
	glyphs_ = copyGlyphPairs(ranges);
	core.appearanceChanged(EngineCore::Change::Glyphs);
}

void MainWindow::rescale(float fontSize) {
	if (fontSize <= 0) return;
	auto& core = engine();
	core.checkThread();
	theme_.fontSize = fontSize;
	core.appearanceChanged(EngineCore::Change::Size);
}

void EngineCore::appearanceChanged(Change change) {
	++appearanceVersion_;
	for (auto& slot : slots_) {
		if (!slot.owner) continue;
		auto& w = slot.owner->native;
		if (w.shouldClose()) continue;
		if ((change == Change::Theme || change == Change::ThemeAndSize) && !w.theme_)
			w.m_Impl->refreshTheme();
		if (change == Change::Palette && !w.palette_) w.m_Impl->refreshTheme();
		if ((change == Change::Size || change == Change::ThemeAndSize) && !w.fontSize_)
			w.m_Impl->requestRescale(mainWindow_.theme_.fontSize);
		if (change == Change::Glyphs && !w.glyphs_) w.m_Impl->refreshGlyphs();
	}
}

bool WindowCore::isMain() const { return engine().mainWindow().id_ == id_; }

wg2::Theme WindowCore::theme() const {
	const auto& main = engine().mainWindow();
	auto result = theme_.value_or(main.theme_);
	result.fontSize = fontSize_.value_or(main.theme_.fontSize);
	const auto& colors = palette_ ? palette_ : main.palette_;
	return colors ? result.withPalette(*colors) : result;
}

wg2::Theme::Tokens WindowCore::palette() const { return theme().tokens(); }

std::span<const wg2::Glyph> WindowCore::extraGlyphs() const {
	if (glyphs_) return *glyphs_;
	return engine().mainWindow().extraGlyphs();
}

void WindowCore::setDefaultTheme(const wg2::Theme& theme) {
	if (isMain()) return engine().mainWindow().setDefaultTheme(theme);
	theme_ = theme;
	fontSize_ = theme.fontSize;
	m_Impl->refreshTheme();
	m_Impl->requestRescale(theme.fontSize);
}

void WindowCore::setTheme(const wg2::Theme& theme) {
	if (isMain()) return engine().mainWindow().setTheme(theme);
	theme_ = theme;
	m_Impl->refreshTheme();
}

void WindowCore::setPalette(const wg2::Theme::Tokens& palette) {
	if (isMain()) return engine().mainWindow().setPalette(palette);
	palette_ = palette;
	m_Impl->refreshTheme();
}

void WindowCore::setExtraGlyphs(std::span<const wg2::Glyph> ranges) {
	if (isMain()) return engine().mainWindow().setExtraGlyphs(ranges);
	glyphs_ = copyGlyphPairs(ranges);
	m_Impl->refreshGlyphs();
}

void WindowCore::rescale(float fontSize) {
	if (fontSize <= 0) return;
	if (isMain()) return engine().mainWindow().rescale(fontSize);
	fontSize_ = fontSize;
	m_Impl->requestRescale(fontSize);
}

void WindowCore::resetTheme() {
	if (isMain()) return setTheme(wg2::Theme::dark());
	theme_.reset();
	m_Impl->refreshTheme();
}

void WindowCore::resetPalette() {
	if (isMain()) return engine().mainWindow().resetPalette();
	palette_.reset();
	m_Impl->refreshTheme();
}

void WindowCore::resetExtraGlyphs() {
	if (isMain()) return setExtraGlyphs({});
	glyphs_.reset();
	m_Impl->refreshGlyphs();
}

void WindowCore::resetFontSize() {
	if (isMain()) return rescale(wg2::Theme::dark().fontSize);
	fontSize_.reset();
	m_Impl->requestRescale(engine().mainWindow().theme_.fontSize);
}

EngineCore::~EngineCore() {
	for (std::size_t i = 0; i < slots_.size(); ++i) {
		if (slots_[i].owner) {
			auto keepAlive = slots_[i].owner->native.m_Impl;
			keepAlive->close();
		}
	}
}

void EngineCore::checkThread() const {
	if (uiThread_ != std::this_thread::get_id()) throw std::logic_error("MKUI: use endpoint.post on worker threads");
}

EngineCore::Owned* EngineCore::lookup(WindowId id) const {
	checkThread();
	if (!id || id.slot >= slots_.size()) return nullptr;
	const auto& slot = slots_[id.slot];
	if (!slot.owner || slot.generation != id.generation || slot.owner->native.shouldClose()) return nullptr;
	return slot.owner.get();
}

WindowCore* EngineCore::getWindow(WindowId id) const {
	auto* instance = lookup(id);
	return instance ? &instance->native : nullptr;
}

WindowId EngineCore::reserve() {
	if (quitting_) throw std::logic_error("MKUI: creating a window during quit");
	std::uint32_t i{};
	while (i < slots_.size() && (slots_[i].reserved || slots_[i].owner ||
		slots_[i].generation == std::numeric_limits<std::uint64_t>::max())) ++i;
	if (i == slots_.size()) slots_.emplace_back();
	slots_[i].reserved = true;
	return {i, ++slots_[i].generation};
}

void EngineCore::bindLifetime(WindowId id, Owned* instance) {
	auto& impl = instance->native.m_Impl;
	impl->hooks().unmount = [instance] {
		instance->native.events().clear();
		instance->business = nullptr;
		instance->retiring.reset();
	};
	impl->hooks().released = [this, id] {
		if (mainWindow_.id_ == id) mainWindow_.id_ = {};
		auto retired = std::move(slots_[id.slot].owner);
	};
}

void EngineCore::retire(WindowId id, std::shared_ptr<void> object) noexcept {
	if (!id || id.slot >= slots_.size()) return;
	auto& slot = slots_[id.slot];
	if (slot.generation != id.generation || !slot.owner || !slot.owner->business) return;
	// 回调里释放外层对象时，将业务寿命延长至安全解绑点。
	auto impl = slot.owner->native.m_Impl;
	slot.owner->retiring = std::move(object);
	slot.owner->business = nullptr;
	impl->beginClose();
	if (!wg2::detail::runningUiLoop) impl->finishClose();
}

void EngineCore::discard(WindowId id, std::unique_ptr<Owned> failed) {
	auto impl = failed->native.m_Impl;
	// 未发布的业务对象不发关闭通知，仍在宿主有效时解绑和析构。
	impl->hooks() = {};
	bindLifetime(id, failed.get());
	impl->beginClose();
	if (impl->finishClose()) return;
	// 运行中仅保留待回收的原生宿主。关闭状态禁止查询，回执到达前不复用槽位。
	slots_[id.slot].owner = std::move(failed);
	loop_.add(std::move(impl));
}

void EngineCore::publish(WindowId id, WindowId parent, Owned* instance) {
	auto* host = lookup(parent);
	if (parent && !host) throw std::runtime_error("MKUI: parent closed during initialization");
	auto& impl = instance->native.m_Impl;
	bindLifetime(id, instance);
	if (host) host->native.m_Impl->addChild(impl);
	loop_.add(impl);
	// 构造和挂载成功后才把主窗的构造期设置发布给其他窗口。
	if (!parent && !mainWindow_.id_) {
		auto& w = instance->native;
		mainWindow_.id_ = id;
		if (auto theme = std::exchange(w.theme_, {})) mainWindow_.setTheme(*theme);
		if (auto size = std::exchange(w.fontSize_, {})) mainWindow_.rescale(*size);
		if (auto palette = std::exchange(w.palette_, {})) mainWindow_.setPalette(*palette);
		if (auto glyphs = std::exchange(w.glyphs_, {})) {
			mainWindow_.glyphs_ = std::move(*glyphs);
			appearanceChanged(Change::Glyphs);
		}
	}
}

void EngineCore::quit() {
	checkThread();
	if (quitting_) return;
	quitting_ = true;
	struct Reset { bool& flag; ~Reset() { flag = false; } } reset{quitting_};
	std::vector<std::shared_ptr<WindowCore::Impl>> roots;
	for (const auto& slot : slots_) {
		if (slot.owner && slot.owner->native.isRoot() && !slot.owner->native.shouldClose())
			roots.push_back(slot.owner->native.m_Impl);
	}
	bool allowed = true;
	for (auto& root : roots) if (root->decide() != CloseAction::Close) allowed = false;
	if (allowed) for (auto& root : roots) root->beginClose();
}

int EngineCore::run() {
	checkThread();
	if (wg2::detail::runningUiLoop) throw std::logic_error("MKUI: nested run");
	loop_.run();
	return 0;
}

} // namespace Mk
