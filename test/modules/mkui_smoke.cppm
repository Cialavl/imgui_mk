export module mkui_smoke;
import std;
import mkui;
import mkui_test_support;

// 模块化冒烟入口：离线上下文里跑布局/控件/输入链路，验证 BMImkui + 夹具模块可用。
export int runSmoke();
