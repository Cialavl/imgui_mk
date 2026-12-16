export module counter.window;
import std;
import mkui;
import counter.model;
import counter.panel;

export struct Counter {
    static constexpr auto title = "计数器";
    CounterModel model;
    Mk::View<Counter> window;

    auto layout() {
        using namespace Mk::ui;
        return component("counter"_id, CounterPanel{}).connect(model);
    }
};

export using CounterWindow = Mk::Window<Counter>;
