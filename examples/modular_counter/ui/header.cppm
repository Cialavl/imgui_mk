export module counter.header;
import std;
import mkui;
import counter.controller;

export namespace CounterHeader {
    auto layout() {
        using namespace Mk::ui;
        return column("header"_id)
            .margin(0)
            .spacing(8)
            .children(
                label("title"_id, "计数器"),
                label("value"_id, "0")
            );
    }

    void bind(auto& area, CounterController& controller) {
        using namespace Mk::ui;
        controller.setOnValue([target = area["value"_id].weak()](std::int64_t value) {
            if (auto* display = target.get()) {
                display->text = std::to_string(value);
            }
        });
    }
}
