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

# 仅公开接口参与安装，新增私有实现单元由源码目录自动收集。
file(GLOB MKUI_IMPL_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

add_library(imgui_mk STATIC ${MKUI_IMPL_SOURCES})
add_library(Mk::mkui ALIAS imgui_mk)
target_sources(imgui_mk PUBLIC
    FILE_SET api TYPE CXX_MODULES BASE_DIRS modules FILES ${MKUI_MODULE_FILES})
set_target_properties(imgui_mk PROPERTIES EXPORT_NAME mkui)
target_compile_features(imgui_mk PUBLIC cxx_std_23)
target_link_libraries(imgui_mk PRIVATE imgui SDL3::SDL3-static Vulkan::Vulkan)
mkui_intellisense(imgui_mk)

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
    target_compile_options(imgui_mk INTERFACE /utf-8 /Zc:preprocessor /DNOMINMAX /D_USE_MATH_DEFINES)
endif()
