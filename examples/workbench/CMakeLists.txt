cmake_minimum_required(VERSION 4.5)
project(workbench LANGUAGES CXX)

# 可单独复制本目录并用安装包构建，也可由上层示例工程加入。
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(CMAKE_CXX_SCAN_FOR_MODULES ON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
    find_package(mkui CONFIG REQUIRED)
    set(workbench_prefix "")
endif()

# 纯 UI、接入业务和它们的冒烟入口共用这两份布局。
set(ui "${workbench_prefix}workbench_ui")
add_library(${ui} STATIC)
target_sources(${ui} PUBLIC FILE_SET CXX_MODULES FILES
    ui/task_buttons.cppm ui/task_layout.cppm)
target_link_libraries(${ui} PUBLIC Mk::mkui)

function(add_workbench variant)
    set(target "${workbench_prefix}workbench_${variant}")
    add_library(${target}_modules STATIC)
    target_sources(${target}_modules PUBLIC FILE_SET CXX_MODULES FILES
        ${variant}/task_panel.cppm ${variant}/workbench.cppm ${ARGN})
    target_link_libraries(${target}_modules PUBLIC ${ui})

    add_executable(${target} main.cpp)
    target_link_libraries(${target} PRIVATE ${target}_modules)
    if(NOT PROJECT_IS_TOP_LEVEL)
        set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        mkui_intellisense(${target}_modules)
        mkui_intellisense(${target})
    endif()
endfunction()

if(NOT PROJECT_IS_TOP_LEVEL)
    mkui_intellisense(${ui})
endif()
add_workbench(pure)
add_workbench(connected
    jobs/task_state.cppm
    jobs/training_job.cppm
    jobs/inference_job.cppm
    jobs/download_job.cppm)
