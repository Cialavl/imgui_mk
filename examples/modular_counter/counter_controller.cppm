export module counter.controller;
import std;
import counter.model;

export class CounterController {
public:
    explicit CounterController(CounterModel& source) : model(source) {}

    void setOnValue(std::function<void(std::int64_t)> callback) {
        onValue = std::move(callback);
    }

    void refresh() const {
        if (onValue) onValue(model.value());
    }

    void add() {
        model.add();
        refresh();
    }

    void sub() {
        model.sub();
        refresh();
    }

    void reset() {
        model.reset();
        refresh();
    }

private:
    CounterModel& model;
    std::function<void(std::int64_t)> onValue;
};
