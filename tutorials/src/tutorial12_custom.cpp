// 教程 12（扩展你自己的控件）启动入口：普通翻译单元。
// C++23 规定 main 不能属于命名模块，所以入口保留普通 TU；
// 业务逻辑在模块 mkui_tutorial.lesson12 的 run() 里（tutorials/modules/lesson12.cppm）。
import std;
import mkui_tutorial.lesson12;

int main() {
	return run();
}
