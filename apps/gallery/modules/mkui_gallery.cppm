export module mkui_gallery;
import std;
import mkui;

// 画廊应用模块（主接口）：装配四个分区，对外只暴露 gallery::run()。
//   :app      应用壳基础部件（菜单/状态栏/检查器窗口/字形表/菜单事件）
//   :pages    30 个演示页
//   :snippets 每页 Code 区示例代码字符串
//   :content  内容区 + 页面骨架 + 组合界面 GalleryLayout / GalleryWindow
export import :app;
export import :content;
export import :pages;
export import :snippets;

// 画廊应用模块：入口 run() 由 main.cpp（普通启动翻译单元）调用。
export namespace gallery {
int run();
}
