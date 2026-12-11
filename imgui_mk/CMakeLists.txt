# Mk::mkui —— C++23 命名模块静态库（方案见 docs/imgui-header-refactor.md）
#
# 目标组成：
#   - PUBLIC CXX_MODULES 文件集 modules/：公开模块接口单元与分区（SDK 安装内容）
#   - PRIVATE src/：模块实现单元（全局模块片段里包含 ImGui/GLAD/GLFW，导出物不含这些头）
#
# 公开模块只导入标准库和其它公开分区，因此消费方构建 BMI 时不需要任何第三方头文件；
# 原生后端（imgui/glad/glfw）只出现在实现单元的编译命令行上。

set(MKUI_MODULE_FILES
    modules/mkui.cppm
    modules/types.cppm
    modules/backend.cppm
    modules/util.cppm
    modules/style.cppm
    modules/widget.cppm
    modules/layout.cppm
    modules/controls.cppm
    modules/controls_atoms.cppm
    modules/controls_input.cppm
    modules/controls_display.cppm
    modules/controls_container.cppm
    modules/controls_composite.cppm
    modules/controls_dock.cppm
    modules/events.cppm
    modules/window_layout.cppm
    modules/window.cppm)

file(GLOB_RECURSE MKUI_IMPL_SOURCES CONFIGURE_DEPENDS src/*.cpp)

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

# 原生后端只进实现单元；glfw 为构建期目标（安装导出由 Mk::imgui 传递 glfw3 包名）
target_link_libraries(imgui_mk PRIVATE
    imgui
    glad
    $<BUILD_INTERFACE:glfw>)
if (WIN32)
    target_link_libraries(imgui_mk PRIVATE imm32 winmm shell32 ole32)
endif()

# 头文件含中文与 windows.h 宏：把编译要求传递给包消费者
if (MSVC)
    target_compile_options(imgui_mk PUBLIC /utf-8 /Zc:preprocessor /DNOMINMAX /D_USE_MATH_DEFINES)
endif()

message(STATUS "mkui: C++23 modules (${CMAKE_CXX_COMPILER_ID}), ${CMAKE_GENERATOR}")