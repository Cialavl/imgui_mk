cmake_minimum_required(VERSION 4.5)
project(imgui_mk VERSION 0.1.0 LANGUAGES CXX)

include(cmake/MkuiProject.cmake)

if(MSVC)
    set(MKUI_SHOWINCLUDES_PREFIX "注意: 包含文件: " CACHE STRING "cl /showIncludes 前缀")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${MKUI_SHOWINCLUDES_PREFIX}")
else()
    if(WIN32)
        add_compile_options(-finput-charset=utf-8 -fexec-charset=utf-8)
    endif()
    add_compile_options(-Wall -Wextra -Werror=return-type)
endif()

find_package(SDL3 3.4.22 CONFIG REQUIRED COMPONENTS SDL3-static)
find_package(Vulkan REQUIRED COMPONENTS glslc)

# Dear ImGui 的普通 C++ 源文件无需参与模块扫描。
add_subdirectory(imgui)
set_property(TARGET imgui PROPERTY CXX_SCAN_FOR_MODULES OFF)
add_subdirectory(imgui_mk)
add_subdirectory(apps)

include(examples/targets.cmake)
mkui_add_examples(mkui_)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(test)
    foreach(variant IN ITEMS pure connected)
        mkui_add_program(check_workbench_${variant}
            SOURCES test/workbench_smoke.cpp
            LIBS mkui_workbench_${variant}_modules)
    endforeach()
endif()

include(cmake/MkuiInstall.cmake)
