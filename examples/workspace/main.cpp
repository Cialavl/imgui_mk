import std;
import mkui;

namespace {
namespace mk = Mk::wg2;
using namespace Mk::ui;
using namespace std::chrono_literals;

struct Progress { int percent{}; };
struct Finished { std::string result; int percent{}; };

// At most one notification per stream. Values and the queued flag change under the same lock.
struct Latest {
	std::mutex mutex;
	int percent{};
	std::uint64_t sequence{};
	bool queued{};
	std::optional<Finished> result;
	std::atomic<int> stepMs{100};
};
struct Changed { std::shared_ptr<Latest> state; };

// 发送失败时只记录目标和动作。进度由新版本覆盖，最终结果始终可从任务状态查询。
template<class Message>
bool deliver(const Mk::Sender<Message>& sender, Mk::WindowId target, Message value, std::string_view action) {
	if (sender.post(std::move(value))) return true;
	std::cerr << std::format("工作台 {} 未入队，目标 {}:{} 已关闭或队列不可用\n", action, target.slot, target.generation);
	return false;
}

struct TrainingState {
	std::string status = "等待训练";
	float fraction{};
};
struct TrainingActions { std::function<void()> cancel; };

namespace TrainingUI {
auto layout(TrainingState& state, TrainingActions& actions) {
	return column("training"_id).margin(18).spacing(12).borrow(state).children(
		label("title"_id, "训练任务"),
		label("status"_id, state.status).borrow(std::as_const(state)),
		progressBar("progress"_id).borrow(std::as_const(state)),
		button("settings"_id, "训练参数"), button("cancel"_id, "取消训练").borrow(actions));
}
}

struct TrainingScreen {
	TrainingState state;
	TrainingActions actions;
	using View = decltype(TrainingUI::layout(state, actions))::View;
	View window;
	explicit TrainingScreen(Mk::window& win) : window(win.mountLayout(TrainingUI::layout(state, actions))) {
		window.onCloseRequest([] { return Mk::CloseAction::Hide; });
		window.setFrameLimit(10);
		window["cancel"_id].onClick([this] {
			if (auto* a = window["cancel"_id].resource(); a && a->cancel) a->cancel();
		});
	}
	void refresh() {
		window["status"_id].text = state.status;
		window["progress"_id].value = state.fraction;
	}
	void onMessage(Progress progress) {
		state.fraction = progress.percent / 100.f;
		state.status = std::format("进度 {}%", progress.percent);
		refresh();
	}
	void onMessage(Finished outcome) {
		state.fraction = outcome.percent / 100.f;
		state.status = std::move(outcome.result);
		refresh();
	}
};

auto waveformLayout() {
	return column("audio"_id).margin(16).spacing(10).children(
		label("title"_id, "波形预览"), plotLines("wave"_id),
		row("rate"_id).margin(0).spacing(6).children(button("slow"_id, "10 Hz"),
			button("normal"_id, "60 Hz"), button("fast"_id, "120 Hz")),
		row("tools"_id).margin(0).spacing(6).children(button("pause"_id, "暂停 / 继续"),
			button("dock"_id, "浮动 / 停回"), button("hide"_id, "隐藏"), button("close"_id, "关闭")));
}

struct Waveform {
	std::vector<float> samples = std::vector<float>(512);
	using View = decltype(waveformLayout())::View;
	View window;
	explicit Waveform(Mk::window& win) : window(win.mountLayout(waveformLayout())) {
		auto* w = &win;
		w->setContinuousRendering(true);
		w->setFrameLimit(60);
		auto& plot = window["wave"_id];
		plot.scaleMin = -1;
		plot.scaleMax = 1;
		plot.size = {0, 120};
		plot.values = &samples;
		w->onFrame([this, w] {
			if (!w->continuousRendering()) return;
			const float phase = float(w->frameIndex() % 120) * std::numbers::pi_v<float> / 60;
			for (int i = 0; i < int(samples.size()); ++i)
				samples[i] = std::sin(i * 0.1f + phase) * std::sin(i * 0.025f - phase);
		});
		window["rate"_id]["slow"_id].onClick([w] { w->setFrameLimit(10); });
		window["rate"_id]["normal"_id].onClick([w] { w->setFrameLimit(60); });
		window["rate"_id]["fast"_id].onClick([w] { w->setFrameLimit(120); });
		window["tools"_id]["pause"_id].onClick([w] { w->setContinuousRendering(!w->continuousRendering()); });
		window["tools"_id]["hide"_id].onClick([w] { w->hide(); });
		window["tools"_id]["close"_id].onClick([w] { w->requestClose(); });
	}
};

auto editorLayout() {
	return column("shell"_id).margin(18).spacing(12).children(
		label("title"_id, "编辑器"), inputText<256>("input"_id),
		label("count"_id, ""), label("progress"_id, "等待任务"),
		row("actions"_id).margin(0).spacing(8).children(
			button("add"_id, "计数"), button("wave"_id, "显示波形"),
			button("training"_id, "训练详情"), button("image"_id, "更换图片")),
		image("art"_id));
}

struct Editor {
	int clicks{};
	bool alternate{};
	using View = decltype(editorLayout())::View;
	View window;
	explicit Editor(Mk::window& win) : window(win.mountLayout(editorLayout())) {
		window["input"_id].placeholder = "在这里输入中文";
		window["count"_id].textFn = [this] { return std::format("点击次数 {}", clicks); };
		window["actions"_id]["add"_id].onClick([this] { ++clicks; mk::requestFrame(); });
		window["actions"_id]["image"_id].onClick([this] { updateImage(); });
		window.onClosing([this] { mk::deleteTexture(window["art"_id].tex); });
		updateImage();
	}
	void updateImage() {
		std::array<std::uint8_t, 128 * 64 * 4> pixels{};
		alternate = !alternate;
		for (int y = 0; y < 64; ++y) for (int x = 0; x < 128; ++x) {
			const int i = 4 * (128 * y + x);
			pixels[i] = alternate ? 2 * x : 220;
			pixels[i + 1] = 4 * y;
			pixels[i + 2] = alternate ? 220 : 2 * x;
			pixels[i + 3] = 255;
		}
		auto& image = window["art"_id];
		image.size = {256, 128};
		image.rounding = 10;
		mk::deleteTexture(image.tex);
		image.tex = mk::loadTextureRGBA(pixels, 128, 64);
		mk::requestFrame();
	}

	std::function<void(Progress)> progress;
	std::function<void(Finished)> finished;
	std::uint64_t seen{};
	bool completed{};
	void onMessage(Changed change) {
		int percent;
		std::optional<Finished> result;
		{
			std::lock_guard lock(change.state->mutex);
			change.state->queued = false;
			if (completed || change.state->sequence <= seen) return;
			seen = change.state->sequence;
			percent = change.state->percent;
			result = change.state->result;
		}
		if (result) return onMessage(std::move(*result));
		window["progress"_id].text = std::format("后台任务 {}%", percent);
		progress({percent});
	}
	void onMessage(Finished result) {
		if (std::exchange(completed, true)) return;
		window["progress"_id].text = result.result;
		finished(std::move(result));
	}
};

namespace AppUI {
auto layout() {
	return row("toolbar"_id).children(
		button("training"_id, "模型训练"), button("inspector"_id, "属性"),
		button("save"_id, "记住布局"), button("restore"_id, "恢复布局"), label("state"_id, ""));
}
using View = decltype(layout())::View;
}

struct App {
	AppUI::View window;
	std::string snapshot;
	explicit App(Mk::window& win) : window(win.mountLayout(AppUI::layout())) {
		win.setLayoutKey("workspace");
		win.setLayout(mk::ColumnLayout{.spacing = 8});
		mk::setSizeOverrides(window.root(), {.fixedH = 48});
		auto& save = window["save"_id];
		auto& restore = window["restore"_id];
		save.onClick([this, &win] {
			snapshot = win.saveWorkspace();
			window["state"_id].text = "布局已保存在内存中";
		});
		restore.onClick([this, &win] {
			const bool ok = !snapshot.empty() && win.restoreWorkspace(snapshot);
			window["state"_id].text = ok ? "已请求恢复" : "请先记住当前布局";
		});
	}
};

namespace NavigationUI {
auto layout() {
	return column("nav"_id).children(
		label("title"_id, "导航"), button("wave"_id, "波形预览"), button("log"_id, "显示 / 隐藏日志"));
}
using View = decltype(layout())::View;
}

struct Navigation {
	NavigationUI::View window;
	explicit Navigation(Mk::window& win) : window(win.mountLayout(NavigationUI::layout())) {
		win.setLayoutKey("navigation");
	}
};

namespace InspectorUI {
auto layout() {
	return column("inspector"_id).children(
		label("title"_id, "属性"), label("status"_id, "进度 0%"),
		button("dock"_id, "浮动 / 停回右侧"), button("hide"_id, "隐藏"));
}
using View = decltype(layout())::View;
}

struct Inspector {
	InspectorUI::View window;
	explicit Inspector(Mk::window& win) : window(win.mountLayout(InspectorUI::layout())) {
		win.setLayoutKey("inspector");
		win.onCloseRequest([] { return Mk::CloseAction::Hide; });
		window["hide"_id].onClick([&win] { win.hide(); });
	}
	void onMessage(Progress p) { window["status"_id].text = std::format("进度 {}%", p.percent); }
};

namespace SettingsUI {
auto layout() {
	return column("settings"_id).children(
		label("title"_id, "模拟训练的单步时长"), button("normal"_id, "标准 100 ms"), button("fast"_id, "快速 30 ms"));
}
using View = decltype(layout())::View;
}

struct Settings {
	SettingsUI::View window;
	explicit Settings(Mk::window& win) : window(win.mountLayout(SettingsUI::layout())) {
		win.setLayoutKey("settings");
		win.onCloseRequest([] { return Mk::CloseAction::Hide; });
	}
};

struct AppendLog { std::string text; };
struct Log {
	static constexpr std::size_t capacity = 1000;
	std::deque<std::string> lines{"训练任务已启动"};
	std::size_t discarded{};
	using View = decltype(virtualList("entries"_id))::View;
	View window;
	explicit Log(Mk::window& win) : window(win.mountLayout(virtualList("entries"_id))) {
		win.setLayoutKey("log");
		window.root().rowCount = int(lines.size());
		window.root().text = [this](int i) {
			if (discarded && !i) return std::format("已丢弃 {} 条早期日志", discarded);
			return lines.at(std::size_t(i) - (discarded ? 1 : 0));
		};
	}
	void onMessage(AppendLog line) {
		if (lines.size() == capacity) { lines.pop_front(); ++discarded; }
		lines.push_back(std::move(line.text));
		window.root().rowCount = int(lines.size()) + (discarded ? 1 : 0);
		window.root().scrollTo = window.root().rowCount - 1;
	}
};

struct Monitor {
	using View = decltype(label("status"_id, ""))::View;
	View window;
	explicit Monitor(Mk::window& win) : window(win.mountLayout(label("status"_id, "等待训练进度"))) {}
	void onMessage(Progress p) { window.root().text = std::format("模型训练 {}%", p.percent); }
	void onMessage(Finished f) { window.root().text = std::move(f.result); }
};

struct Workspace {
	Mk::WindowHandle<App> main;
	Mk::WindowHandle<Navigation> nav;
	Mk::WindowHandle<Editor> editor;
	Mk::WindowHandle<Inspector> inspector;
	Mk::WindowHandle<Log> log;
	Mk::WindowHandle<Settings> settings;
	Mk::WindowHandle<Monitor> monitor;
	std::shared_ptr<Latest> updates = std::make_shared<Latest>();
	Mk::WindowHandle<Waveform> wave;
	Mk::WindowHandle<TrainingScreen> training;
	std::jthread worker;
	std::string status = "等待任务";

	void showWave() {
		if (!wave) {
			wave = editor.createChild<Waveform>("波形预览", Mk::Embedded::bottom(240));
			wave.getWindow()->setLayoutKey("waveform");
			wave.get()->window["tools"_id]["dock"_id].onClick([self = wave] {
				if (self.getWindow()->embedded()) self.floatOut(Mk::Floating().size(540, 340).center());
				else self.dock(Mk::Embedded::bottom(240));
			});
		}
		wave.show();
	}
	template<class Screen, class Message>
	void send(const Mk::WindowHandle<Screen>& target, Message message, std::string_view action) {
		if (!deliver(target.template endpoint<Message>(), target.id(), std::move(message), action))
			++misses;
	}

	unsigned misses{};
	void showTraining() {
		training.show();
		std::optional<Finished> result;
		{
			std::lock_guard lock(updates->mutex);
			result = updates->result;
		}
		if (!result || !editor || !training) return;
		if (!editor.get()->completed) send(editor, *result, "重新查询训练结果");
		else if (training.get()->state.status != result->result) send(training, *result, "恢复训练结果");
	}

	void bind() {
		nav = main.createChild<Navigation>("导航", Mk::Embedded::left(240).limits(120, 420));
		editor = main.createChild<Editor>("编辑器", Mk::Embedded::fill());
		editor.getWindow()->setLayoutKey("editor");
		inspector = main.createChild<Inspector>("属性", Mk::Embedded::right(320).limits(160, 560));
		log = main.createChild<Log>("日志", Mk::Embedded::bottom(200).limits(80, 480));
		training = main.createChild<TrainingScreen>("模型训练", Mk::Floating().size(800, 600).center());
		training.getWindow()->setLayoutKey("training");
		settings = training.createChild<Settings>("训练参数", Mk::Floating().size(480, 360).center().modal());
		monitor = Mk::engine().create<Monitor>("独立监视器", 360, 160);
		training.get()->actions.cancel = [this] { worker.request_stop(); };
		training.get()->window["settings"_id].onClick([self = settings] { self.show(); });
		auto changeStep = [this](int ms) { updates->stepMs = ms; settings.hide(); };
		settings.get()->window["normal"_id].onClick([changeStep] { changeStep(100); });
		settings.get()->window["fast"_id].onClick([changeStep] { changeStep(30); });
		nav.get()->window["wave"_id].onClick([this] { showWave(); });
		nav.get()->window["log"_id].onClick([self = log] {
			if (auto* w = self.getWindow()) w->visible() ? self.hide() : self.show();
		});
		inspector.get()->window["dock"_id].onClick([self = inspector] {
			if (self.getWindow()->embedded()) self.floatOut(Mk::Floating().size(360, 420).center());
			else self.dock(Mk::Embedded::right(320).limits(160, 560));
		});
		main.get()->window["inspector"_id].onClick([self = inspector] { self.show(); });
		main.get()->window["training"_id].onClick([this] { showTraining(); });
		nav.show();
		editor.show();
		inspector.show();
		log.show();
		monitor.show();

		auto& screen = *editor.get();
		screen.window["actions"_id]["wave"_id].onClick([this] { showWave(); });
		screen.window["actions"_id]["training"_id].onClick([this] { showTraining(); });
		screen.progress = [this](Progress p) {
			status = std::format("训练进度 {}%", p.percent);
			send(training, p, "训练进度");
			send(inspector, p, "属性进度");
			if (monitor) send(monitor, p, "监视器进度");
			if (p.percent % 10 == 0) send(log, AppendLog{status}, "进度日志");
		};
		screen.finished = [this](Finished result) {
			status = result.result;
			send(log, AppendLog{status}, "完成日志");
			send(inspector, Progress{result.percent}, "最终进度");
			if (monitor) send(monitor, result, "监视器结果");
			send(training, std::move(result), "训练结果");
		};
	}

	~Workspace() { worker.request_stop(); if (worker.joinable()) worker.join(); }
};
} // namespace

int main(int argc, char** argv) try {
	const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
	auto& engine = Mk::engine();
	Workspace app;
	app.main = engine.create<App>("示例工作台", 1480, 960);
	app.bind();
	app.main.show();
	app.showWave();
	auto update = app.editor.endpoint<Changed>();
	auto done = app.editor.endpoint<Finished>();
	app.worker = std::jthread([smoke, latest = app.updates, target = app.editor.id(), update, done](std::stop_token stop) {
		for (int n = 1; n <= 100 && !stop.stop_requested(); ++n) {
			std::this_thread::sleep_for(smoke ? 3ms : std::chrono::milliseconds(latest->stepMs.load()));
			if (stop.stop_requested()) break;
			{
				std::lock_guard lock(latest->mutex);
				latest->percent = n;
				++latest->sequence;
				if (std::exchange(latest->queued, true)) continue;
			}
			if (!deliver(update, target, Changed{latest}, "合并进度")) {
				std::lock_guard lock(latest->mutex);
				latest->queued = false;
			}
		}
		Finished result{stop.stop_requested() ? "已取消" : "训练完成"};
		{
			std::lock_guard lock(latest->mutex);
			result.percent = latest->percent;
			latest->result = result;
		}
		if (!deliver(done, target, std::move(result), "训练结束"))
			std::cerr << "训练结果已保留，可在打开训练窗口时查询\n";
	});

	bool completed = false, hidden = false, independent = false;
	const auto trainingId = app.training.id();
	const auto oldTraining = app.training.endpoint<Progress>();
	int tick = 0;
	if (smoke) {
		auto* shell = app.main.getWindow();
		shell->setContinuousRendering(true);
		shell->setFrameLimit(30);
		shell->onFrame([&, shell] {
			++tick;
			if (tick == 3) app.showTraining();
			if (tick == 4) app.wave.floatOut();
			if (tick == 5) app.training.requestClose();
			if (tick == 6) app.wave.hide();
			if (tick == 7) {
				hidden = app.training && !app.training.getWindow()->visible();
				app.showTraining();
			}
			if (tick == 8) app.wave.show();
			if (tick == 10) {
				auto* w = app.wave.getWindow();
				auto bounds = w->layoutState();
				bounds.width += 60;
				w->restoreLayout(bounds);
				w->setVsync(false);
				app.editor.get()->updateImage();
			}
			if (tick == 12) app.wave.dock(Mk::Embedded::bottom(240));
			if (tick == 15) app.wave.requestClose();
			if (tick == 18) app.showWave();
			if (tick == 22) shell->rescale(23);
			if (tick == 35) {
				completed = app.wave && app.training && hidden && app.training.id() == trainingId &&
					app.training.getWindow()->visible() && app.status == "训练完成" && !app.misses &&
					app.wave.getWindow()->frameIndex() > 1 && app.training.get()->state.fraction == 1 &&
					app.training.get()->state.status == app.status && app.log && app.log.get()->lines.back() == app.status;
				app.main.requestClose();
			}
		});
		auto* monitor = app.monitor.getWindow();
		monitor->setContinuousRendering(true);
		monitor->setFrameLimit(30);
		monitor->onFrame([&] {
			if (app.main) return;
			independent = !app.training && !app.settings && !app.editor && !app.log &&
				!oldTraining.post({0}) && app.monitor.get()->window.root().text == "训练完成";
			app.monitor.requestClose();
		});
	}
	const auto result = engine.run();
	if (smoke) {
		std::lock_guard lock(app.updates->mutex);
		completed = completed && independent && app.updates->result && app.updates->result->percent == 100;
		std::println("workspace smoke: frames={} result={} hidden={} independent={} misses={} completed={}",
			tick, app.updates->percent, hidden, independent, app.misses, completed);
		if (!completed) return 2;
	}
	return result;
} catch (const std::exception& e) {
	std::cerr << e.what() << '\n';
	return 1;
}
