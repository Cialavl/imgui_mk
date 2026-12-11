// 教程 08（主题与自适应）启动入口：普通翻译单元。
// C++23 规定 main 不能属于命名模块，所以入口保留普通 TU；
// 业务逻辑在模块 mkui_tutorial.lesson08 的 run() 里（tutorials/modules/lesson08.cppm）。
import std;
import mkui_tutorial.lesson08;

int main() {
	return run();
}
