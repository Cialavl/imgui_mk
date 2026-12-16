module mkui_gallery:pages_application;
import std;
import mkui;
import :actions;
import :snippets;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto themeLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("row"_id).children(button("dark"_id, "Dark"), button("light"_id, "Light"),
							   button("accent"_id, "Accent 红")),
		label("scopeNote"_id, "局部主题可用 Colored 装饰件"),
		column("compact"_id)
			.spacing(2)
			.children(button("compact1"_id, "紧凑按钮一"), button("compact2"_id, "紧凑按钮二")),
		label("rescaleNote"_id, "rescale(24) 会同步缩放字号、行高和间距"),
		button("rescale"_id, "切换字号 18 / 24"));
}

struct PageTheme {
	static constexpr const char* title = "主题与自适应";
	static constexpr const char* desc = "两个窗口同步切换主题和字号，局部样式由控件指定。";
	static constexpr auto code = snips::kTheme;
	decltype(Mk::ui::part(themeLayout())) root{themeLayout()};

	void configure(Mk::WindowCore& win) {
		auto& buttons = root["row"_id];
		auto apply = [bus = &win.events()](const ui::Theme& theme) { bus->emit(Mk::ThemeChanged{theme}); };
		buttons["dark"_id].onClick([apply] { apply(ui::Theme::dark()); });
		buttons["light"_id].onClick([apply] { apply(ui::Theme::light()); });
		buttons["accent"_id].onClick([apply] { apply(ui::Theme::dark().withAccent({1, 0, 0, 1})); });
		root["rescale"_id].onClick(
			[bus = &win.events()] { bus->emit(Rescale{ui::metrics::fontSize() >= 23.5f ? 18.f : 24.f}); });
	}
};

inline auto windowsLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("gal"_id), labelText("ins"_id),
		button("toggle"_id, "显示/隐藏 Inspector"), textWrapped("note"_id));
}

struct PageWindow {
	static constexpr const char* title = "多窗口链接";
	static constexpr const char* desc = "主窗口和检查器各自调度帧，UI 线程通过带代次的窗口 ID 读取帧号。";
	static constexpr auto code = snips::kMultiWindow;

	Mk::WindowId inspector;
	decltype(Mk::ui::part(windowsLayout().bind("ins"_id, std::as_const(inspector)))) root{
		windowsLayout().bind("ins"_id, std::as_const(inspector))};
	Mk::EventSubscription connected;

	void configure(Mk::WindowCore& win) {
		auto& main = root["gal"_id];
		main.name = "Gallery 帧";
		main.valueFn = [window = &win] { return std::to_string(window->frameIndex()); };
		auto& frames = root["ins"_id];
		frames.name = "Inspector 帧";
		frames.valueFn = [&frames] { return frameText(*frames.resource()); };
		connected =
			win.events().on<InspectorConnected>([this](const auto& message) { inspector = message.id; });
		root["toggle"_id].onClick([bus = &win.events()] { bus->emit(ToggleInspector{}); });
		root["note"_id].text = "Inspector 关闭时隐藏，Gallery 关闭后跟随退出。";
	}
};

struct FileInfo {
	std::string path;
	std::uintmax_t size{};
	bool binary{};
	bool missing{};

	static FileInfo read(std::string path) {
		FileInfo result{std::move(path)};
		if (result.path.empty())
			return result;
		const auto native = std::filesystem::path(std::u8string(result.path.begin(), result.path.end()));
		std::error_code error;
		const auto length = std::filesystem::file_size(native, error);
		std::ifstream stream(native, std::ios::binary);
		if (error || !stream) {
			result.missing = true;
			return result;
		}
		result.size = length;
		std::array<char, 1024> bytes{};
		stream.read(bytes.data(), bytes.size());
		const std::string_view header(bytes.data(), static_cast<std::size_t>(stream.gcount()));
		result.binary = header.contains('\0');
		result.missing = stream.bad();
		return result;
	}
};

inline auto fileLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		button("open"_id, "选文件…"), labelText("size"_id),
		ellipsisLabel("path"_id), labelText("binaryText"_id),
		labelText("missingText"_id));
}

struct PageFile {
	static constexpr const char* title = "文件对话框";
	static constexpr const char* desc = "FileDialog 异步打开系统文件选择器，窗口收到结果后更新文件信息。";
	static constexpr auto code = snips::kFile;
	std::shared_ptr<FileInfo> file = std::make_shared<FileInfo>();
	std::jthread reader;
	std::shared_ptr<std::atomic_bool> reading = std::make_shared<std::atomic_bool>(false);
	ui::FileDialog dialog;
	decltype(Mk::ui::part(fileLayout().bind("size"_id, std::as_const(*file)).bind("path"_id, std::as_const(*file)))) root{
		fileLayout().bind("size"_id, std::as_const(*file)).bind("path"_id, std::as_const(*file))};
	Mk::EventSubscription open;

	void configure(Mk::WindowCore& win) {
		auto request = [bus = &win.events()] { bus->emit(OpenFile{}); };
		root["open"_id].onClick(request);
		auto& size = root["size"_id];
		size.name = "文件大小";
		size.valueFn = [&size] { return std::to_string(size.resource()->size) + " bytes"; };
		auto& path = root["path"_id];
		path.valueFn = [&path] { return path.resource()->path.empty() ? "(none)" : path.resource()->path; };
		auto& binary = root["binaryText"_id];
		binary.name = "二进制";
		binary.value = "是";
		ui::setVisibleFn(binary, [this] { return file->binary; });
		auto& missing = root["missingText"_id];
		missing.name = "错误";
		missing.valueFn = [this] { return dialog.error().empty() ? "文件不可读" : dialog.error(); };
		ui::setVisibleFn(missing, [this] { return file->missing || !dialog.error().empty(); });
		open = win.events().on<OpenFile>([this](const OpenFile&) {
			if (reading->load()) return;
			dialog.open("Open File", {{"Text/Code", "*.txt;*.md;*.cpp;*.h;*.hpp;*.json;*.xml;*.ini;*.log"},
									  {"All files", "*.*"}});
		});
		win.addShortcut(ui::Key::O, request, true);
		win.watchFileDialog(dialog, [this, target = win.poster()](ui::FileDialog::Result result) {
			if (result.status != ui::FileDialog::Status::Selected) return;
			reading->store(true);
			reader = std::jthread([target, weak = std::weak_ptr(file), busy = reading, path = std::move(result.path)]() mutable {
				FileInfo info;
				try { info = FileInfo::read(std::move(path)); }
				catch (...) { info.missing = true; }
				if (!target.post([weak, busy, info = std::move(info)]() mutable {
					if (auto model = weak.lock()) *model = std::move(info);
					busy->store(false);
				})) busy->store(false);
			});
		});
	}
};

// FnRender 页的裸绘制桥：自带演示值，不依赖任何外部状态
struct FnDrawerImpl {
	void operator()() const {
		ui::backend::ProgressBar(0.42f, ui::Vec2(-std::numeric_limits<float>::min(), 0.0f),
								 "FnRender 演示条");
	}
};

inline auto fnRenderLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		drawWith("fnView"_id, FnDrawerImpl{}),
		label("note"_id, "上方进度条用 backend 绘制函数画出，由 FnWidget 节点挂入 wg2 布局。"));
}

struct PageFnRender {
	static constexpr const char* title = "FnRender 裸绘制";
	static constexpr const char* desc =
		"wg2 FnWidget 包装裸 backend 绘制函数（F 类型默认构造，状态用指针捕获）。";
	static constexpr std::string_view code = snips::kFnRender;
	decltype(Mk::ui::part(fnRenderLayout())) root{fnRenderLayout()};

	void configure(Mk::WindowCore&) {

		root["fnView"_id].fn = FnDrawerImpl{}; // 自带演示值，不再依赖共享状态
	}
};
} // namespace gallery
