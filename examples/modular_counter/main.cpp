import mkui;
import counter.window;

int main() {
    CounterWindow counter;
    counter.show();
    return Mk::engine().run();
}
