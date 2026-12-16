# 第 13 课　静态布局与动态列表

[配套程序](../modules/lesson13.cppm) 的构建目标是 `tutorial13`。工具栏、设置区和滚动区在编译期确定结构。只有滚动区内的列表需要在运行时增删项目。

## 布局与路径

```cpp
namespace Lesson13UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("status"_id),
		row("toolbar"_id).children(
			button("add"_id, ""),
			button("del"_id, ""),
			button("toggle"_id, "")),
		column("settings"_id).children(
			label("hint"_id, ""),
			sliderF("volume"_id),
			checkBox("mute"_id)),
		scroll("listwin"_id, runtimeList("list"_id)));
}
}
```

声明 `Mk::View<Lesson13> window;` 并让 `layout()` 返回 `Lesson13UI::layout()`。在 `init()` 中可以按路径设置属性。

```cpp
using namespace Mk::ui;
window["toolbar"_id]["add"_id].label = "添加";
window["settings"_id]["volume"_id].value = &volume;
```

## 动态列表 opt-in

`RuntimeList` 是静态树里常用的动态入口：它内部用 `AnyWidget` 做类型擦除，
保留渲染期安全增删（pending + 墓碑），普通控件不携带这些能力。

```cpp
window["toolbar"_id]["add"_id].onClick = [&] {
    ++added;
    auto label = std::make_unique<Label<Id("item")>>("列表项 #" + std::to_string(added));
    AnyWidget any = AnyWidget::own(std::move(label));
    any.idname = "item" + std::to_string(added);
    window["listwin"_id]["list"_id].add(std::move(any));
};

window["toolbar"_id]["del"_id].onClick = [&] {
    window["listwin"_id]["list"_id].removeLast();
};
```

## 布局入口

```cpp
auto& engine = Mk::engine();
Mk::Window<Lesson13> screen(Mk::Floating{}.size(1280, 800));
screen.show();
return engine.run();
```
