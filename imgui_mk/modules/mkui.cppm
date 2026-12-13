export module mkui;
import std;

// Mk::mkui —— 应用只需 import std; import mkui; 即可得到全部公开接口。
// 主接口负责组装 SDK：按依赖方向重导出各接口分区。

export import :util;
export import :types;
export import :backend;
export import :style;
export import :widget;
export import :layout;
export import :controls;
export import :builder;
export import :window_layout;
export import :events;
export import :window;
export import :engine;
