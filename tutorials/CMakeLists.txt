cmake_minimum_required(VERSION 4.5)
project(mkui_tutorials LANGUAGES CXX)

# mkui 教程程序（独立工程）：通过 find_package(mkui) 使用已安装的 mkui 包，
# 不再依赖 imgui_mk 源码树。
#
# 每课一个可执行目标：
#   modules/lessonNN.cppm         模块接口单元（export module mkui_tutorial.lessonNN; export int run()）
#   src/tutorialNN_<name>.cpp     普通启动 TU（import 模块并定义 main）
# 这两者一一对应，用户要求「每个可执行目标只含自己的启动 TU 和模块」。
#
# 依赖默认就位（本机安装习惯，2026-12 起统一在 C:/Cpp_Libs/mt/lib/Release 下）：
#   mkui  -> C:/Cpp_Libs/mt/lib/Release/mkui（cmake --install ... --prefix C:/Cpp_Libs/mt/lib/Release/mkui）
#   glfw3 -> C:/Cpp_Libs/mt/lib/Release/glfw（3.5.1 静态 /MT）
#   Assimp-> C:/Cpp_Libs/mt/lib/Release/assimp（6.0.6 静态 /MT）
# 换机器或换目录时用 -DMKUI_ROOT=... / -DGLFW3_ROOT=... / -DASSIMP_ROOT=... 覆盖即可。
#
# 注意：mkui 包是单一配置（Release）安装的，这里默认也用 Release，避免 CRT 不匹配（/MD vs /MDd）。

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

# import std 与命名模块依赖 Ninja 生成器的模块扫描（CMake 4.5 + MSVC 基线）
if (NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(FATAL_ERROR "mkui 教程使用 C++23 命名模块与 import std，要求 Ninja 生成器（当前：${CMAKE_GENERATOR}）。")
endif ()

if (MSVC)
    # mkui 安装包按静态 CRT 构建（Release /MT，Debug 对应 /MTd）：消费方保持一致
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
endif ()

# ---- 依赖定位：默认使用本机安装位置，可用 -Dxxx_ROOT=... 覆盖 ----
set(MKUI_ROOT   "C:/Cpp_Libs/mt/lib/Release/mkui" CACHE PATH "mkui 安装前缀（含 lib/cmake/mkui）")
set(GLFW3_ROOT  "C:/Cpp_Libs/mt/lib/Release/glfw"   CACHE PATH "glfw3 安装前缀（含 lib/cmake/glfw3）")
set(ASSIMP_ROOT "C:/Cpp_Libs/mt/lib/Release/assimp" CACHE PATH "Assimp 安装前缀（含 lib/cmake/assimp-*）")
list(APPEND CMAKE_PREFIX_PATH "${MKUI_ROOT}" "${GLFW3_ROOT}" "${ASSIMP_ROOT}")

# mkui 包：mkuiConfig.cmake 内部已 find_dependency(glfw3 / Assimp)
find_package(mkui REQUIRED)
message(STATUS "mkui package: ${mkui_DIR}")

# 每课一个可执行文件：tutorial00..13 / tutorial99。
# 按文件名映射：src/tutorialNN_*.cpp（启动 TU）↔ modules/lessonNN.cppm（业务模块）。
set(LESSONS 00 01 02 03 04 05 06 07 08 09 10 11 12 13 99)
foreach (lesson IN LISTS LESSONS)
    set(lesson_module "${CMAKE_CURRENT_SOURCE_DIR}/modules/lesson${lesson}.cppm")
    if (NOT EXISTS "${lesson_module}")
        message(FATAL_ERROR "缺少教程模块：${lesson_module}")
    endif ()

    file(GLOB lesson_starter CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tutorial${lesson}_*.cpp")
    list(LENGTH lesson_starter lesson_starter_count)
    if (NOT lesson_starter_count EQUAL 1)
        message(FATAL_ERROR "教程 tutorial${lesson} 的启动 TU 必须恰好一个，实际 ${lesson_starter_count} 个：${lesson_starter}")
    endif ()

    set(lesson_target "tutorial${lesson}")
    add_executable(${lesson_target})
    target_sources(${lesson_target}
        PUBLIC
            FILE_SET api TYPE CXX_MODULES
            FILES "${lesson_module}"
        PRIVATE
            ${lesson_starter})
    set_target_properties(${lesson_target} PROPERTIES
        CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(${lesson_target} PRIVATE Mk::mkui)
    message(STATUS "教程目标 ${lesson_target}: ${lesson_module} + ${lesson_starter}")
endforeach ()
