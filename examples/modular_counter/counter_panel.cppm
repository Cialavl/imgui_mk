export module counter.panel;
import std;
import mkui;
import counter.header;
import counter.buttons;

export struct CounterPanel {
    Mk::View<CounterPanel> ui;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(12).children(
            CounterHeader::layout(), CounterButtons::layout()
        );
    }

    void connect(auto& model);
    void refresh(const auto& model);
};

void CounterPanel::connect(auto& model) {
    using namespace Mk::ui;
    auto& buttons = ui["buttons"_id];
    buttons["add"_id].onClick([this, &model] { model.add(); refresh(model); });
    buttons["sub"_id].onClick([this, &model] { model.sub(); refresh(model); });
    buttons["reset"_id].onClick([this, &model] { model.reset(); refresh(model); });
    refresh(model);
}

void CounterPanel::refresh(const auto& model) {
    using namespace Mk::ui;
    ui["header"_id]["value"_id].text = std::to_string(model.value);
}
