// 教程 02（立即模式与每帧 UI）启动入口：普通翻译单元。
// C++23 规定 main 不能属于命名模块，所以入口保留普通 TU；
// 业务逻辑在模块 mkui_tutorial.lesson02 的 run() 里（tutorials/modules/lesson02.cppm）。
import std;
import mkui_tutorial.lesson02;

int main() {
	return run();
}
