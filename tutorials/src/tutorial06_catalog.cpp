// 教程 06（控件目录巡礼）启动入口：普通翻译单元。
// C++23 规定 main 不能属于命名模块，所以入口保留普通 TU；
// 业务逻辑在模块 mkui_tutorial.lesson06 的 run() 里（tutorials/modules/lesson06.cppm）。
import std;
import mkui_tutorial.lesson06;

int main() {
	return run();
}
