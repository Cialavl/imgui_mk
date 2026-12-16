export module task.state;
import std;

export struct TaskState {
    std::string status = "等待开始";
    float progress = 0.0f;
    bool running = false;

    void reset() {
        status = "等待开始";
        progress = 0.0f;
        running = false;
    }
};
