export module counter.buttons;
import std;
import mkui;

export namespace CounterButtons {
    auto layout() {
        using namespace Mk::ui;
        return row("buttons"_id).margin(0).spacing(8).children(
            button("add"_id, "增加"),
            button("sub"_id, "减少"),
            button("reset"_id, "重置")
        );
    }
}
