# 源码工程、独立示例和教程共用同一套编译约定。
include_guard(GLOBAL)
if(NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(FATAL_ERROR "MKUI 的 C++23 模块工程使用 Ninja，请指定 -G Ninja")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "构建配置" FORCE)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    option(MKUI_STATIC_RUNTIME "MSVC 静态运行库（/MT、/MTd）" ON)
    if(MKUI_STATIC_RUNTIME)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    add_compile_options(/utf-8 /Zc:preprocessor /DNOMINMAX /D_USE_MATH_DEFINES /EHsc /bigobj)

    option(MKUI_INTELLISENSE "为 VS 按目标整理本次构建的模块索引" ON)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/MkuiTargets.cmake")
