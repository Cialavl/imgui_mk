export module counter.window;
import std;
import mkui;
import counter.model;
import counter.controller;
import counter.ui;

export class CounterWindow {
public:
    explicit CounterWindow(Mk::window& w)
        : controller(model),
          window(w.mountLayout(CounterUI::layout())) {
        CounterUI::bind(window, controller);
        controller.refresh();
    }

    void setActionsEnabled(bool enabled) {
        using namespace Mk::ui;
        window["buttons"_id].enabled = enabled;
    }

    CounterWindow(const CounterWindow&) = delete;
    CounterWindow& operator=(const CounterWindow&) = delete;
    CounterWindow(CounterWindow&&) = delete;
    CounterWindow& operator=(CounterWindow&&) = delete;

private:
    CounterModel model;
    CounterController controller;
    CounterUI::View window;
};
