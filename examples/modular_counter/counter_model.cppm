export module counter.model;
import std;

export class CounterModel {
public:
    [[nodiscard]] std::int64_t value() const { return count; }

    void add() {
        if (count < std::numeric_limits<std::int64_t>::max()) ++count;
    }

    void sub() {
        if (count > std::numeric_limits<std::int64_t>::min()) --count;
    }

    void reset() { count = 0; }

private:
    std::int64_t count{};
};
