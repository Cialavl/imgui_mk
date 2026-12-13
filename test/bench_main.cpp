// 微基准启动 TU（普通翻译单元，只 import 模块）
import std;
import mkui_bench;

int main(int argc, char** argv) {
	if (argc == 1) return runBench();
	if (argc != 2 && argc != 5) return 2;
	return runAcceptanceBench(argv[1], argc == 5 ? std::atoi(argv[2]) : 10,
		argc == 5 ? std::atoi(argv[3]) : 60, argc == 5 ? std::atoi(argv[4]) : 3);
}
