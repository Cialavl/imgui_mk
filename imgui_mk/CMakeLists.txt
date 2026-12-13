# Mk::mkui —— C++23 命名模块静态库（见 docs/mkui-design.md#engineering）
#
# 目标组成：
#   - PUBLIC CXX_MODULES 文件集 modules/：公开模块接口单元与分区（SDK 安装内容）
#   - PRIVATE src/：模块实现单元（全局模块片段里包含 ImGui/SDL3/Vulkan，导出物不含这些头）
#
# 公开模块只导入标准库和其它公开分区，因此消费方构建 BMI 时不需要任何第三方头文件；
# 原生后端（imgui/SDL3/Vulkan）只出现在实现单元的编译命令行上。

set(MKUI_MODULE_FILES
    modules/mkui.cppm
    modules/types.cppm
    modules/backend.cppm
    modules/util.cppm
    modules/style.cppm
    modules/widget.cppm
    modules/layout.cppm
    modules/builder.cppm
    modules/controls.cppm
    modules/controls_atoms.cppm
    modules/controls_input.cppm
    modules/controls_display.cppm
    modules/controls_container.cppm
    modules/controls_composite.cppm
    modules/controls_dock.cppm
    modules/events.cppm
    modules/window_layout.cppm
    modules/engine.cppm
    modules/window.cppm)

set(MKUI_IMPL_SOURCES
    src/backend_core.cpp src/backend_draw.cpp src/backend_input.cpp
    src/backend_items.cpp src/backend_scope.cpp src/backend_widgets.cpp
    src/canvas.cpp src/controls_composite_local.cpp src/controls_container_local.cpp
    src/controls_display_local.cpp src/controls_dock_local.cpp src/controls_input_local.cpp
    src/fonts.cpp src/models.cpp src/platform_impl.cpp src/style.cpp src/texture.cpp
    src/ui_queue.cpp src/widget_support.cpp src/window_impl.cpp src/engine.cpp src/window_registry.cpp)

add_library(imgui_mk STATIC)
target_sources(imgui_mk
    PUBLIC
        FILE_SET api TYPE CXX_MODULES
        BASE_DIRS modules
        FILES ${MKUI_MODULE_FILES}
    PRIVATE
        ${MKUI_IMPL_SOURCES})

set_target_properties(imgui_mk PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    EXPORT_NAME mkui)

target_compile_features(imgui_mk PUBLIC cxx_std_23)

target_link_libraries(imgui_mk PRIVATE imgui ${MKUI_NATIVE_LIBS})
target_sources(imgui_mk PRIVATE src/platform_sdl3.cpp src/renderer_vulkan.cpp
    src/vulkan_device.cpp src/vulkan_swapchain.cpp src/frame_packet.cpp src/vulkan_recorder.cpp)
target_include_directories(imgui_mk PRIVATE "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>")
foreach(stage vert frag)
    set(shader "${CMAKE_CURRENT_SOURCE_DIR}/shaders/ui.${stage}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/ui.${stage}.inc")
    add_custom_command(OUTPUT "${output}"
        COMMAND Vulkan::glslc -mfmt=c -O "${shader}" -o "${output}"
        DEPENDS "${shader}" VERBATIM)
    target_sources(imgui_mk PRIVATE "${output}")
endforeach()
if (WIN32)
    target_link_libraries(imgui_mk PRIVATE imm32 winmm shell32 ole32)
endif()

# 头文件含中文与 windows.h 宏：把编译要求传递给包消费者
if (MSVC)
    target_compile_options(imgui_mk PUBLIC /utf-8 /Zc:preprocessor /DNOMINMAX /D_USE_MATH_DEFINES)
endif()

message(STATUS "mkui: C++23 modules (${CMAKE_CXX_COMPILER_ID}), ${CMAKE_GENERATOR}")
