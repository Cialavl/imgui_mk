import std;
import mkui;
import counter.window;

int main() {
    auto& en = Mk::engine();
    auto counter = en.create<CounterWindow>("计数器");
    counter.show();
    return en.run();
}
