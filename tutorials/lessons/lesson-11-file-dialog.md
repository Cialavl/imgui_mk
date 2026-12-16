# 第 11 课　异步文件对话框

配套程序位于 [lesson11.cppm](../modules/lesson11.cppm)，构建目标为 `tutorial11`。通过 `import mkui;` 使用 `Mk::wg2::FileDialog`。

## 11.1 绑定发起窗口

把对话框和显示路径的字符串作为窗口业务对象的成员。在 `init()` 中绑定一次，随后由按钮回调发起选择。

```cpp
using Dialog = Mk::wg2::FileDialog;
// 成员变量
Dialog dlg;
std::string lastPath;

void init() {
    auto& mainWindow = window.host();
    mainWindow.watchFileDialog(dlg, [this](Dialog::Result result) {
        switch (result.status) {
        case Dialog::Status::Selected:
            lastPath = std::move(result.path);
            break;
        case Dialog::Status::Cancelled:
            lastPath = "已取消";
            break;
        case Dialog::Status::Failed:
            lastPath = "打开失败 " + result.error;
            break;
        }
    });
}
```

## 11.2 发起请求

```cpp
dlg.open("选择文件", {{"文本", "*.txt;*.md"}, {"所有文件", "*.*"}});
// 保存文件可用 dlg.save("保存为", "untitled.txt")
// 目录选择可用 dlg.pickFolder("选择目录")
```

三种调用均异步返回。每次打开前会重新查找逻辑窗口当前的原生宿主，面板浮动或停回后无需重新绑定。`busy()` 表示系统选择尚未完成。上一次结果未消费时，重复打开请求会被忽略。

## 11.3 回调和生命周期

SDL 回调复制路径或错误信息，随后向发起窗口的队列投递。选择结果在 UI 线程处理，窗口隐藏时也可收到。队列暂满时保留结果并重试。窗口关闭或对话框销毁后，迟到结果无法再调用业务回调。

需要读取文件内容时，将路径交给后台任务，把处理结果投递回窗口。Gallery 的文件对话框页面演示了异步读取文件头。

未使用 `watchFileDialog` 的独立对话框可在 UI 线程调用 `dlg.poll(result)`。托管和手动获取两种方式应选用一种，避免提前取走已投递的结果。

## 练习

添加一个选择目录按钮。取消时保留上次路径，失败时在单独的文本控件中显示 `result.error`。
