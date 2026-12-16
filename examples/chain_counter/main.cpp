import std;
import mkui;

namespace {
namespace mk = Mk::wg2;

using namespace Mk::ui;

namespace CounterUI {

// 视图声明。这里只出现控件、ID、文案和布局。
auto layout() {

    return column("root"_id)
        .margin(20)
        .spacing(12)
        .children(
            label("title"_id, "计数器"),
            label("value"_id, ""),
            row("buttons"_id)
                .margin(0)
                .spacing(8)
                .children(
                    button("add"_id,   "增加"),
                    button("sub"_id,   "减少"),
                    button("reset"_id, "重置")
                )
        );
}

} // namespace CounterUI

struct CounterView {
    static constexpr auto title = "MKUI 计数器";
    Mk::View<CounterView> window;
    auto layout() -> decltype(CounterUI::layout()) { return CounterUI::layout(); }

    void onAdd(auto action) {
        listen(window["buttons"_id]["add"_id], std::move(action));
    }

    void onSub(auto action) {
        listen(window["buttons"_id]["sub"_id], std::move(action));
    }

    void onReset(auto action) {
        listen(window["buttons"_id]["reset"_id], std::move(action));
    }

    void bindValue(auto read) {
        window["value"_id].textFn = [read = std::move(read)] {
            return std::to_string(read());
        };
    }

private:
    static void listen(auto& button, auto action) {
        button.onClick([action = std::move(action)] {
            action();
            mk::requestFrame();
        });
    }
};

// 模型可以单独放入一个只依赖标准库的文件。
class CounterModel {
public:
    void add() {
        if (count_ < std::numeric_limits<std::int64_t>::max()) ++count_;
    }

    void sub() {
        if (count_ > std::numeric_limits<std::int64_t>::min()) --count_;
    }

    void reset() { count_ = 0; }
    [[nodiscard]] std::int64_t value() const { return count_; }

private:
    std::int64_t count_ = 0;
};

// 控制器只有连接工作，用一个函数即可，不持有控件路径。
void bindCounter(CounterView& view, CounterModel& model) {
    view.onAdd([&model] { model.add(); });
    view.onSub([&model] { model.sub(); });
    view.onReset([&model] { model.reset(); });
    view.bindValue([&model] { return model.value(); });
}

} // namespace

// 模型先于包装器构造，连接期间地址稳定。
int main(int argc, char** argv) {
    CounterModel model, peerModel;
    auto& engine = Mk::engine();
    Mk::Window<CounterView> handle(Mk::Floating{}.size(600, 400));
    auto& view = handle.business();
    auto& window = handle.host();
    bindCounter(view, model);
    handle.show();
    const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
    bool passed = false, closingPeer = false;
    std::optional<Mk::Window<CounterView>> second;
    Mk::WindowRef<CounterView> peer;
    if (smoke) {
        second.emplace(Mk::Floating{}.size(460, 280));
        second->setTitle("独立计数器");
        peer = second->weak();
        bindCounter(*peer.get(), peerModel);
        peer.show();
        window.setContinuousRendering(true);
        window.setFrameLimit(60);
        window.onFrame([&] {
            if (window.frameIndex() > 240) {
                passed = false;
                peer.close();
                window.close();
                return;
            }
            if (window.frameIndex() < 2) return;
            auto& buttons = view.window["buttons"_id];
            if (closingPeer) {
                if (peer) return;
                buttons["sub"_id].onClick();
                passed &= model.value() == -1 && view.window["value"_id].textFn() == "-1";
                window.close();
                return;
            }
            if (!peer || peer.getWindow()->frameIndex() < 1) return;
            auto& other = *peer.get();
            auto& peerButtons = other.window["buttons"_id];
            auto shows = [&](int a, int b) {
                return view.window["value"_id].textFn() == std::to_string(a) && model.value() == a
                    && other.window["value"_id].textFn() == std::to_string(b) && peerModel.value() == b;
            };
            passed = shows(0, 0);
            buttons["add"_id].onClick();
            passed &= shows(1, 0);
            peerButtons["sub"_id].onClick();
            passed &= shows(1, -1);
            buttons["reset"_id].onClick();
            passed &= shows(0, -1);
            peerButtons["reset"_id].onClick();
            passed &= shows(0, 0);
            closingPeer = true;
            peer.close();
        });
    }
    engine.run();
    if (smoke) {
        passed &= closingPeer && !peer && !handle && model.value() == -1;
        std::println("counter smoke: first={} peer={} passed={}", model.value(), peerModel.value(), passed);
    }
    return smoke && !passed ? 2 : 0;
}
