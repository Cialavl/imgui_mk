import std;
import mkui;
import workbench;

using namespace Mk::ui;

bool checkPanels(auto& app) {
	auto& a = app["training"_id].ui;
	auto& b = app["inference"_id].ui;
	auto& c = app["download"_id].ui;
	if (&a.root() == &b.root() || &b.root() == &c.root() || &a.root() == &c.root()) return false;
	if (a["title"_id].caption() != "模型训练" || b["title"_id].caption() != "模型推理"
		|| c["title"_id].caption() != "模型下载") return false;
	if constexpr (requires { app->training; }) {
		auto start = [](auto& ui) { ui["buttons"_id]["start"_id].onClick(); };
		start(a);
		if (app->training.currentEpoch != 40 || app->inference.completed || app->download.downloadedMB) return false;
		start(b);
		if (app->inference.completed != 2 || app->download.downloadedMB) return false;
		start(c);
		if (app->download.downloadedMB != 800) return false;
		if (a["progress"_id].currentValue() != .4f || b["progress"_id].currentValue() != .2f
			|| c["progress"_id].currentValue() != .8f) return false;
		b["buttons"_id]["pause"_id].onClick();
		if (b["status"_id].caption() != "推理已暂停" || !app->training.state.running) return false;
		c["buttons"_id]["reset"_id].onClick();
		return !app->download.downloadedMB && c["status"_id].caption() == "等待开始"
			&& app->inference.completed == 2 && app->training.currentEpoch == 40;
	} else {
		return !a["buttons"_id]["start"_id].onClick && !b["buttons"_id]["start"_id].onClick
			&& !c["buttons"_id]["start"_id].onClick;
	}
}

int main() {
	WorkbenchWindow app(Mk::Floating{}.size(800, 740));
	auto view = app["training"_id].ui;
	bool passed = false;
	int frames = 0;
	app.host().setContinuousRendering(true);
	app.host().onFrame([&] {
		if (++frames == 2) passed = checkPanels(app);
		if (frames == 4) app.close();
	});
	app.show();
	Mk::engine().run();
	std::println("workbench frames={} panels={} detached={}", frames, passed, !view.valid());
	return passed && !view.valid() ? 0 : 1;
}
