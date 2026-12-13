export module mkui_bench;
import std;
import mkui;
import mkui_test_support;

// wg2 微基准模块：文本度量 / 截断的每帧成本（不进 ctest，手动运行）。
// 实现在实现单元 bench_wg2.cpp；入口 runBench() 由普通 TU bench_main.cpp 调用。

export int runBench();
export int runAcceptanceBench(std::string_view scenario, int warmup, int seconds, int rounds);
