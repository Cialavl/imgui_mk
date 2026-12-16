export module counter.header;
import std;
import mkui;

export namespace CounterHeader {
    auto layout() {
        using namespace Mk::ui;
        return column("header"_id).margin(0).spacing(8).children(
            label("title"_id, "计数器"),
            label("value"_id, "0")
        );
    }
}
