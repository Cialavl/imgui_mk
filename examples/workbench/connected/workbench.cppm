export module workbench;
import std;
import mkui;
import task.panel;
import training.job;
import inference.job;
import download.job;

export struct Workbench {
    static constexpr auto title = "任务管理";

    TrainingJob training;
    InferenceJob inference;
    DownloadJob download;

    Mk::View<Workbench> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(16).children(
            component("training"_id, TaskPanel{"模型训练"})
                .connect(training),

            component("inference"_id, TaskPanel{"模型推理"})
                .connect(inference),

            component("download"_id, TaskPanel{"模型下载"})
                .connect(download)
        );
    }
};

export using WorkbenchWindow = Mk::Window<Workbench>;
