// 教程 04（原子控件与状态外置绑定）启动入口：普通翻译单元。
// C++23 规定 main 不能属于命名模块，所以入口保留普通 TU；
// 业务逻辑在模块 mkui_tutorial.lesson04 的 run() 里（tutorials/modules/lesson04.cppm）。
import std;
import mkui_tutorial.lesson04;

int main() {
	return run();
}
