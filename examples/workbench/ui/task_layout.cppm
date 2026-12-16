export module task.layout;
import std;
import mkui;
import task.buttons;

export namespace TaskUI {
    auto layout(const std::string& title) {
        using namespace Mk::ui;
        return column("root"_id).margin(12).spacing(8).children(
            label("title"_id, title),
            label("status"_id, "等待开始"),
            progressBar("progress"_id),
            TaskButtons::layout()
        );
    }
}
