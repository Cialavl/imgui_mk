export module training.job;
import std;
export import task.state;

export struct TrainingJob {
    TaskState state;
    static constexpr int epochs = 100;
    int currentEpoch = 0;
    float learningRate = 0.001f;

    void start() {
        state.running = true;
        std::println("启动模型训练，轮数={}，学习率={}", epochs, learningRate);
        update(40);
    }

    void update(int epoch) {
        currentEpoch = std::clamp(epoch, 0, epochs);
        state.progress = static_cast<float>(currentEpoch) / epochs;
        state.status = std::format("正在训练 · 第 {} 轮，共 {} 轮", currentEpoch, epochs);
    }

    void pause() {
        state.running = false;
        state.status = "训练已暂停";
    }

    void reset() {
        currentEpoch = 0;
        state.reset();
    }
};
