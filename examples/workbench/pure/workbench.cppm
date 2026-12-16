export module workbench;
import std;
import mkui;
import task.panel;

export struct Workbench {
    static constexpr auto title = "任务管理";
    Mk::View<Workbench> window;

    auto layout() {
        using namespace Mk::ui;
        return column("root"_id).margin(20).spacing(16).children(
            component("training"_id, TaskPanel{"模型训练"}),
            component("inference"_id, TaskPanel{"模型推理"}),
            component("download"_id, TaskPanel{"模型下载"})
        );
    }
};

export using WorkbenchWindow = Mk::Window<Workbench>;
