# 源码工程通过别名链接当前库，独立工程通过同名导入目标链接 SDK。
function(mkui_add_examples prefix)
    set(root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    file(GLOB entries CONFIGURE_DEPENDS "${root}/*/main.cpp")
    foreach(entry IN LISTS entries)
        get_filename_component(dir "${entry}" DIRECTORY)
        get_filename_component(name "${dir}" NAME)
        if(name MATCHES "^[_.]" OR name STREQUAL "workbench")
            continue()
        endif()
        if(name STREQUAL "window_layout")
            set(name window_layout_demo)
        endif()
        file(GLOB_RECURSE sources CONFIGURE_DEPENDS RELATIVE "${dir}"
            "${dir}/*.cpp" "${dir}/*.cppm" "${dir}/*.ixx")
        list(FILTER sources EXCLUDE REGEX "(^|/)(build|out|CMakeFiles|[.]vs)/")
        list(TRANSFORM sources PREPEND "${dir}/")
        mkui_add_program("${prefix}${name}" SOURCES ${sources})
    endforeach()

    # 两种工作台导出同名模块，由子工程分别组织依赖。
    set(workbench_prefix "${prefix}")
    add_subdirectory("${root}/workbench" "${CMAKE_CURRENT_BINARY_DIR}/workbench")
endfunction()
