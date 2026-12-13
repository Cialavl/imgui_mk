# Dear ImGui v1.93.1 (non-docking, ocornut/imgui)
add_library(imgui STATIC src/imgui.cpp src/imgui_draw.cpp src/imgui_tables.cpp
    src/imgui_widgets.cpp src/imgui_demo.cpp)
target_sources(imgui PRIVATE src/imgui_impl_sdl3.cpp)
target_link_libraries(imgui PRIVATE SDL3::SDL3-static)

# 模块化迁移后 imgui 头文件只在 mkui 实现单元内部使用，不随 SDK 安装/导出
target_include_directories(imgui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)