module mkui_gallery:pages;
import std;
import mkui;
import :app;
import :content;
import :pages_layout;
import :pages_foundation;
import :pages_atoms;
import :pages_containers;
import :pages_application;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

template <class Content> using Demo = ui::FramedPage<Content, PageFrame>;
using ui::PageGroup;

// 唯一的页面清单。顺序同时决定导航、页码、生命周期遍历和渲染回调。
using Catalog = std::tuple<
	PageGroup<"布局", Demo<PageLayoutBasic>, Demo<PageLayoutSize>, Demo<PageLayoutGrid>,
			  Demo<PageLayoutRuntime>, Demo<PageLayoutDynamic>, Demo<PageDock>>,
	PageGroup<"wg 体系", Demo<PageBase>, Demo<PageLifecycle>, Demo<PageWg2>, Demo<PageWg2Catalog>,
			  Demo<PageLayout>, Demo<PageSplit>>,
	PageGroup<"原子控件", Demo<PageText>, Demo<PageButton>,
			  PageGroup<"输入", Demo<PageInput>, Demo<PageNumber>, Demo<PageDrag>, Demo<PageSelect>>,
			  Demo<PageFeedback>>,
	PageGroup<"容器控件", Demo<PageContainer>, Demo<PageTab>, Demo<PageMenu>, Demo<PageTable>>,
	PageGroup<"弹窗与颜色", Demo<PagePopup>, Demo<PageColor>>, PageGroup<"装饰件", Demo<PageDeco>>,
	PageGroup<"应用", Demo<PageTheme>, Demo<PageWindow>, Demo<PageFile>, Demo<PageFnRender>>>;

// 业务配置由窗口构造函数显式发起。目录注册、选择映射和解绑由 PageBook 负责。
template<class Content>
void configureDemo(Demo<Content>& page, Mk::WindowCore& win) { page.content.configure(win); }

template<ui::FixedString Title, class... Entries>
void configureDemo(PageGroup<Title, Entries...>& group, Mk::WindowCore& win) {
	std::apply([&](auto&... child) { (configureDemo(child, win), ...); }, group.children);
}

struct ContentArea {
	// 页面回调借用目录内的对象，目录从构造到卸载都保持同一地址。
	ContentArea() = default;
	ContentArea(const ContentArea&) = delete;
	ContentArea& operator=(const ContentArea&) = delete;

	static constexpr auto id = ui::Id("content");
	ui::PageBook<"book", StatusBar, void, Catalog> root;
	ui::ChromeSlot chromeSlot{};

	void configure(Mk::WindowCore& win) {
		std::apply([&](auto&... group) { (configureDemo(group, win), ...); }, root.pages);
		root.footer().configure(win);
		root.footer().root.child["stPageTitle"_id].textFn = [this] {
			const char* title = root.currentTitle();
			return std::string(title ? title : "");
		};
		win.addShortcut(ui::Key::PageDown, [this] { stepPage(1); });
		win.addShortcut(ui::Key::PageUp, [this] { stepPage(-1); });
		if (const char* env = std::getenv("GALLERY_START_PAGE")) {
			const std::string_view text(env);
			int page{};
			const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), page);
			if (ec == std::errc{} && end == text.data() + text.size())
				root.current = page;
		}
	}

	void stepPage(int delta) {
		const auto n = root.pageCount();
		if (n > 0)
			root.select((root.current + delta % n + n) % n);
	}
};
} // namespace gallery
