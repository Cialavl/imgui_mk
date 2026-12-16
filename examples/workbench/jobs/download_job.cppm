export module download.job;
import std;
export import task.state;

export struct DownloadJob {
    TaskState state;
    std::string filename = "model.bin";
    static constexpr int totalMB = 1000;
    int downloadedMB = 0;

    void start() {
        state.running = true;
        std::println("启动文件下载，文件={}", filename);
        update(800);
    }

    void update(int sizeMB) {
        downloadedMB = std::clamp(sizeMB, 0, totalMB);
        state.progress = static_cast<float>(downloadedMB) / totalMB;
        state.status = std::format("正在下载 · {} MB / {} MB", downloadedMB, totalMB);
    }

    void pause() {
        state.running = false;
        state.status = "下载已暂停";
    }

    void reset() {
        downloadedMB = 0;
        state.reset();
    }
};
