export module counter.ui;
import std;
import mkui;
import counter.controller;
import counter.header;
import counter.buttons;

export namespace CounterUI {
    auto layout() {
        using namespace Mk::ui;
        return column("root"_id)
            .margin(20)
            .spacing(12)
            .children(
                CounterHeader::layout(),
                CounterButtons::layout()
            );
    }

    using View = decltype(layout())::View;

    void bind(View& window, CounterController& controller) {
        using namespace Mk::ui;
        CounterHeader::bind(window["header"_id], controller);
        CounterButtons::bind(window["buttons"_id], controller);
    }
}
