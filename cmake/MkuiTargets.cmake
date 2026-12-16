include_guard(GLOBAL)

# 每个目标只使用一个搜索目录。同名的 workbench 模块按目标和配置隔离。
function(mkui_intellisense target)
    if(NOT MSVC OR NOT MKUI_INTELLISENSE)
        return()
    endif()
    set(ifc "${CMAKE_BINARY_DIR}/isense/$<CONFIG>/${target}")
    target_compile_options(${target} PRIVATE /ifcSearchDir "${ifc}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}"
            "-DMODULE_MAP=$<TARGET_INTERMEDIATE_DIR:${target}>/CXXModules.json"
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            "-DIFC_DIR=${ifc}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/StageIntellisenseIfc.cmake"
        VERBATIM)
endfunction()

# 普通源码留在目标中，模块接口交给 CMake 的 CXX_MODULES 文件集。
function(mkui_add_program target)
    cmake_parse_arguments(PARSE_ARGV 1 app "" "" "SOURCES;LIBS")
    set(modules ${app_SOURCES})
    list(FILTER modules INCLUDE REGEX "[.](cppm|ixx)$")
    list(FILTER app_SOURCES EXCLUDE REGEX "[.](cppm|ixx)$")
    add_executable(${target} ${app_SOURCES})
    if(modules)
        target_sources(${target} PRIVATE FILE_SET CXX_MODULES FILES ${modules})
    endif()
    target_link_libraries(${target} PRIVATE Mk::mkui ${app_LIBS})
    mkui_intellisense(${target})
endfunction()
