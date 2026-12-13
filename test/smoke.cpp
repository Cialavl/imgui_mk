module mkui_smoke;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		++failures;
		std::println("[smoke] FAIL {}", what);
	}
	else {
		std::println("[smoke] ok   {}", what);
	}
}

} // namespace

int runSmoke() {
	wg2test::Harness h;

	int clicks = 0;
	Label<Id("title")> title;
	title.text = "hello modules";
	Button<Id("ok")> button;
	button.label = "OK";
	button.onClick = [&] { ++clicks; };
	CheckBox<Id("check")> checkBox;
	checkBox.name = "Mute";
	bool checked = false;
	checkBox.checked = &checked;

	VBox<Id("root"), Label<Id("title")>, Button<Id("ok")>, CheckBox<Id("check")>> root;
	root.at<Id("title")>().text = title.text;
	root.at<Id("ok")>().label = "OK";
	root.at<Id("ok")>().onClick = [&] { ++clicks; };
	root.at<Id("check")>().name = "Mute";
	root.at<Id("check")>().checked = &checked;

	const Rect rect{10.0f, 10.0f, 300.0f, 200.0f};
	h.layoutFrame(root, rect);
	check(root.at<Id("ok")>().label == "OK", "tree path access");
	check(itemStateOf(root.at<Id("ok")>()).id != 0, "item state id captured");

	// 点击按钮中心（VBox 里第二个子项 = 按钮）
	const Rect btnRect = itemStateOf(root.at<Id("ok")>()).rect;
	check(btnRect.w > 0.0f && btnRect.h > 0.0f, "button rect submitted");
	h.click(btnRect.x + btnRect.w * 0.5f, btnRect.y + btnRect.h * 0.5f,
		[&] { layout(root, rect); });
	check(clicks >= 1, "button onClick fired");

	// RuntimeList：动态添加/查找
	RuntimeList<Id("list")> list;
	auto dynamic = AnyWidget::own(std::make_unique<Label<Id("dyn")>>(std::string("dynamic")));
	dynamic.idname = "dyn";
	list.add(std::move(dynamic));
	check(list.size() == 1 && list.findById("dyn") && !list.findById("missing"), "runtime list add/find");
	h.layoutFrame(list, Rect{10.0f, 220.0f, 300.0f, 100.0f});

	// 主题/度量
	const float fs = metrics::fontSize();
	check(fs > 0.0f, "metrics::fontSize during frame");
	check(metrics::frameHeight() > 0.0f, "metrics::frameHeight");

	std::println("[smoke] {}", failures == 0 ? "PASS" : "FAILED");
	return failures == 0 ? 0 : 1;
}
