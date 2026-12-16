export module counter.model;
import std;

export struct CounterModel {
    std::int64_t value{};

    void add() {
        if (value < std::numeric_limits<std::int64_t>::max()) ++value;
    }

    void sub() {
        if (value > std::numeric_limits<std::int64_t>::min()) --value;
    }

    void reset() { value = 0; }
};
