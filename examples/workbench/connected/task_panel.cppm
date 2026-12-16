export module task.panel;
import std;
import mkui;
import task.layout;

export struct TaskPanel {
    std::string title;
    Mk::View<TaskPanel> ui{};

    auto layout() {
        return TaskUI::layout(title);
    }

    void connect(auto& job);
    void refresh(const auto& state);
};

void TaskPanel::connect(auto& job) {
    using namespace Mk::ui;
    auto& buttons = ui["buttons"_id];

    buttons["start"_id].onClick([this, &job] {
        job.start();
        refresh(job.state);
    });

    buttons["pause"_id].onClick([this, &job] {
        job.pause();
        refresh(job.state);
    });

    buttons["reset"_id].onClick([this, &job] {
        job.reset();
        refresh(job.state);
    });

    refresh(job.state);
}

void TaskPanel::refresh(const auto& state) {
    using namespace Mk::ui;
    ui["status"_id].text = state.status;
    ui["progress"_id].value = state.progress;

    auto& buttons = ui["buttons"_id];
    buttons["start"_id].enabled = !state.running;
    buttons["pause"_id].enabled = state.running;
    buttons["reset"_id].enabled = state.running || state.progress > 0.0f;
}
