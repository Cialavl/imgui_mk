// mkui 控件画廊应用入口（普通启动翻译单元）：
//   只写 import std; import mkui_gallery;，业务逻辑在模块实现单元 gallery_run.cpp
//   的 gallery::run()（崩溃自诊断 / 字形登记 / 主题设置 / 构造主窗口并跑主循环）。
import std;
import mkui_gallery;

int main() {
	return gallery::run();
}
