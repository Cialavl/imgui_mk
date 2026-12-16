export module inference.job;
import std;
export import task.state;

export struct InferenceJob {
    TaskState state;
    std::string modelPath = "model.onnx";
    std::string inputFile = "input.wav";
    static constexpr int total = 10;
    int completed = 0;

    void start() {
        state.running = true;
        std::println("启动模型推理，模型={}，输入={}", modelPath, inputFile);
        update(2);
    }

    void update(int count) {
        completed = std::clamp(count, 0, total);
        state.progress = static_cast<float>(completed) / total;
        state.status = std::format("正在推理 · {}/{}", completed, total);
    }

    void pause() {
        state.running = false;
        state.status = "推理已暂停";
    }

    void reset() {
        completed = 0;
        state.reset();
    }
};
