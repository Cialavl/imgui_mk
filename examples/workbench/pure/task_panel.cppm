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
};
