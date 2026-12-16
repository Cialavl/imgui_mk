export module task.buttons;
import std;
import mkui;

export namespace TaskButtons {
    auto layout() {
        using namespace Mk::ui;
        return row("buttons"_id).margin(0).spacing(8).children(
            button("start"_id, "开始"),
            button("pause"_id, "暂停"),
            button("reset"_id, "重置")
        );
    }
}
