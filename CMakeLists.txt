# 生产方/消费方统一基线：CMake 4.5+、MSVC、Ninja（import std 仅 Ninja 生成器支持）
cmake_minimum_required(VERSION 4.5)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(imgui_mk LANGUAGES CXX)

if (NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(FATAL_ERROR "mkui 使用 C++23 命名模块与 import std，要求 Ninja 生成器（当前：${CMAKE_GENERATOR}）。\n"
        "请用：cmake -S . -B build/<配置> -G Ninja -DCMAKE_BUILD_TYPE=<配置>")
endif ()

# ============ 构建选项：静态运行库 ============
# /MT（Debug 为 /MTd）：静态库与可执行文件不依赖 MSVCP/VCRUNTIME 动态库。
option(MKUI_STATIC_RUNTIME "MSVC 静态运行库（/MT、/MTd）" ON)
if (MSVC AND MKUI_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

find_package(SDL3 3.4.22 CONFIG REQUIRED COMPONENTS SDL3-static)
find_package(Vulkan REQUIRED COMPONENTS glslc)
set(MKUI_NATIVE_LIBS SDL3::SDL3-static Vulkan::Vulkan)

if (MSVC)
    add_compile_options(/Zc:preprocessor /utf-8 /DNOMINMAX /D_USE_MATH_DEFINES /EHsc /bigobj)

    set(MKUI_SHOWINCLUDES_PREFIX "注意: 包含文件: " CACHE STRING "cl /showIncludes 前缀")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${MKUI_SHOWINCLUDES_PREFIX}")
else()
    if (WIN32)
        add_compile_options(-finput-charset=utf-8 -fexec-charset=utf-8)
    endif()
    add_compile_options(-Wall -Wextra -Werror=return-type)
endif()

add_subdirectory(imgui)
add_subdirectory(imgui_mk)

# Gallery 由应用子工程提供，使用独立的安装组件。
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/CMakeLists.txt")
    add_subdirectory(apps)
endif()

include(CTest)
add_subdirectory(test)

# ============ 最小消费方示例（SDK 入口形式：import std; import mkui;）============
include(examples/targets.cmake)
mkui_add_examples(mkui_ imgui_mk)

# ============ 安装静态库包（find_package(mkui) 可发现）============
# 部署布局（模块化 SDK）：
#   share/mkui/modules/*.cppm      公开模块接口单元（消费方用自己的工具链生成 BMI）
#   lib/mkui/bmi/<配置>/*.ifc      MSVC 编译的公开模块与分区
#   lib/imgui_mk.lib imgui.lib 静态库
#   lib/cmake/mkui/mkuiConfig.cmake + mkuiTargets.cmake（导出 Mk::mkui / Mk::imgui）
# 消费方：指定 MKUI 安装前缀 CMAKE_PREFIX_PATH 后
#         find_package(mkui REQUIRED) → target_link_libraries(app PRIVATE Mk::mkui)
#         C++ 源文件写 import std; import mkui;（Ninja 生成器 + CMake 4.5+）
include(CMakePackageConfigHelpers)
set(mkui_VERSION 0.1.0)

install(TARGETS imgui_mk
    EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
    FILE_SET api DESTINATION share/mkui/modules
    CXX_MODULES_BMI DESTINATION "lib/mkui/bmi/$<CONFIG>")

install(FILES imgui/LICENSE.txt DESTINATION share/mkui/licenses/imgui)
install(TARGETS imgui
    EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin)

install(EXPORT mkuiTargets
    FILE mkuiTargets.cmake
    NAMESPACE Mk::
    CXX_MODULES_DIRECTORY modules
    DESTINATION lib/cmake/mkui)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mkuiConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfig.cmake"
    INSTALL_DESTINATION lib/cmake/mkui)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfigVersion.cmake"
    VERSION ${mkui_VERSION}
    COMPATIBILITY SameMajorVersion)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfigVersion.cmake"
    DESTINATION lib/cmake/mkui)

# 文档与 SDK 一起安装。当前规范和历史资料分别放在 docs/ 与 docs/archive/。
option(MKUI_INSTALL_DOCS "安装 MKUI 文档、教程和归档资料" ON)
if (MKUI_INSTALL_DOCS)
    install(SCRIPT cmake/install_docs.cmake COMPONENT docs)
endif()
