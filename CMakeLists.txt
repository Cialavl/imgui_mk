# 生产方/消费方统一基线：CMake 4.5+、MSVC、Ninja（import std 仅 Ninja 生成器支持）
cmake_minimum_required(VERSION 4.5)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(imgui_mk LANGUAGES CXX)

if (NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(FATAL_ERROR "mkui 使用 C++23 命名模块与 import std，要求 Ninja 生成器（当前：${CMAKE_GENERATOR}）。\n"
        "请用：cmake -S . -B out/build/<配置> -G Ninja -DCMAKE_BUILD_TYPE=<配置>")
endif ()

# ============ 构建选项：静态运行库 + GLFW 源码依赖 ============
# /MT（Debug 为 /MTd）：静态库与可执行文件不依赖 MSVCP/VCRUNTIME 动态库。
option(MKUI_STATIC_RUNTIME "MSVC 静态运行库（/MT、/MTd）" ON)
if (MSVC AND MKUI_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# GLFW 来源：优先源码目录（默认 C:\Cpp_Libs\src\glfw-3.5.1），源码不在时回退已安装的 glfw3 包。
option(MKUI_GLFW_FROM_SOURCE "从源码构建 GLFW（源码目录不存在时自动回退 find_package(glfw3)）" ON)
set(MKUI_GLFW_SOURCE_DIR "C:/Cpp_Libs/src/glfw-3.5.1" CACHE PATH "GLFW 源码目录")
# glfw3 已安装包的候选前缀（每个前缀下须有 lib/cmake/glfw3/glfw3Config.cmake）。
# 本机约定：GLFW 3.5.1 静态 /MT 装在 C:/Cpp_Libs/mt/lib/Release/glfw（2026-12-07 装，见 README）。
# 多前缀用分号分隔；只有真的含 config 的目录才会被拿来定位，用户自己设的 glfw3_DIR 优先。
set(MKUI_GLFW_PREFIX "C:/Cpp_Libs/mt/lib/Release/glfw;C:/Program Files/glfw3"
    CACHE STRING "glfw3 安装前缀候选（含 lib/cmake/glfw3）")
set(MKUI_GLFW_BUILT_FROM_SOURCE OFF)
if (MKUI_GLFW_FROM_SOURCE AND EXISTS "${MKUI_GLFW_SOURCE_DIR}/CMakeLists.txt")
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS   OFF CACHE BOOL "" FORCE)
    add_subdirectory("${MKUI_GLFW_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/glfw-build" EXCLUDE_FROM_ALL)
    set(MKUI_GLFW_BUILT_FROM_SOURCE ON)
    message(STATUS "GLFW: 源码 ${MKUI_GLFW_SOURCE_DIR}")
else()
    # 1) 先按常规搜索（用户已用 CMAKE_PREFIX_PATH / glfw3_DIR 指好时走这里）
    find_package(glfw3 CONFIG QUIET)
    # 2) 未命中再按本机约定前缀逐个探测（PATHS + NO_DEFAULT_PATH，命中后 glfw3_DIR 自动入缓存）
    if (NOT glfw3_FOUND)
        foreach(_mkui_glfw_prefix IN LISTS MKUI_GLFW_PREFIX)
            if (EXISTS "${_mkui_glfw_prefix}/lib/cmake/glfw3/glfw3Config.cmake")
                find_package(glfw3 CONFIG REQUIRED PATHS "${_mkui_glfw_prefix}" NO_DEFAULT_PATH)
                if (glfw3_FOUND)
                    message(STATUS "GLFW: 自动命中已安装包 ${_mkui_glfw_prefix}")
                endif()
                break()
            endif()
        endforeach()
        unset(_mkui_glfw_prefix)
    endif()
    if (NOT glfw3_FOUND)
        message(FATAL_ERROR
            "找不到 GLFW：源码目录 ${MKUI_GLFW_SOURCE_DIR} 不存在，已安装的 glfw3 包也没找到。\n"
            "二选一：\n"
            "  1) 用已安装包：-DMKUI_GLFW_PREFIX=<含 lib/cmake/glfw3 的前缀>（本机默认 C:/Cpp_Libs/mt/lib/Release/glfw）；\n"
            "  2) 用源码：把 glfw-3.5.1 源码放到 ${MKUI_GLFW_SOURCE_DIR}，或 -DMKUI_GLFW_SOURCE_DIR=<源码目录>。")
    endif()
    message(STATUS "GLFW: find_package(glfw3) ${glfw3_DIR}")
endif()

# ============ Assimp：可选依赖（本仓库 imgui 源码未 include <assimp/...>）============
# 已安装包的候选前缀（每个前缀下须有 lib/cmake/assimp-*/assimpConfig.cmake）。
# 本机约定：Assimp 6.0.6 静态 /MT 装在 C:/Cpp_Libs/mt/lib/Release/assimp（2026-12-08 编译安装）。
set(MKUI_ASSIMP_PREFIX "C:/Cpp_Libs/mt/lib/Release/assimp;C:/Program Files (x86)/Assimp;C:/Program Files/Assimp"
    CACHE STRING "Assimp 安装前缀候选（含 lib/cmake/assimp-*）")
find_package(Assimp CONFIG QUIET)
if (NOT Assimp_FOUND)
    foreach(_mkui_assimp_prefix IN LISTS MKUI_ASSIMP_PREFIX)
        file(GLOB _mkui_assimp_cfg "${_mkui_assimp_prefix}/lib/cmake/assimp-*/assimpConfig.cmake")
        if (_mkui_assimp_cfg)
            find_package(Assimp CONFIG REQUIRED PATHS "${_mkui_assimp_prefix}" NO_DEFAULT_PATH)
            if (Assimp_FOUND)
                message(STATUS "Assimp: 自动命中已安装包 ${_mkui_assimp_prefix}")
            endif()
            break()
        endif()
    endforeach()
    unset(_mkui_assimp_prefix)
    unset(_mkui_assimp_cfg)
endif()
if (NOT Assimp_FOUND)
    message(STATUS "Assimp: 未找到（可选依赖，构建继续；可用 -DMKUI_ASSIMP_PREFIX=... 指定）")
endif()

if (MSVC)
    add_compile_options(/Zc:preprocessor /utf-8 /DNOMINMAX /D_USE_MATH_DEFINES /EHsc /bigobj)

    # 依赖表：Ninja 以 msvc 模式解析 cl /showIncludes 输出建头文件依赖。
    # 坑：中文版 VS 的 cl 输出是 UTF-8（"注意: 包含文件: "），但不同 CMake 写 rules.ninja 的转码行为不同：
    #   - CMake 4.3.x（VS 自带）：会把前缀按系统 ANSI(GBK) 转码 → 必须给“乱码串”，转码后才等于 UTF-8；
    #   - CMake 4.4+：原样写 UTF-8 → 给正常中文串。
    # 若前缀字节与 cl 输出不一致，Ninja 依赖表为空 → 改头文件不重编 → 新旧头文件 ODR 混用
    #（曾表现为 std::clamp 断言崩溃）。英文版 VS 可用 -DMKUI_SHOWINCLUDES_PREFIX="Note: including file: " 覆盖。
    #
    # 注意：前缀在**配置时**写进 <build>/CMakeFiles/rules.ninja。升级 CMake（跨过 4.4 分界）后，
    # 旧构建目录里仍是旧前缀 → 依赖表继续为空、改头文件不重编，表现为"改了代码没效果"。
    # 排查：看 rules.ninja 的 msvc_deps_prefix 是否等于 cl 实际输出（中文 VS 是「注意: 包含文件: 」）；
    # 修复：重新 configure 该构建目录（必要时 --clean-first 全量重编）。
    if (NOT DEFINED CACHE{MKUI_SHOWINCLUDES_PREFIX})
        set(MKUI_SHOWINCLUDES_PREFIX "注意: 包含文件: " CACHE STRING "cl /showIncludes 前缀（随 VS 语言本地化）")
    endif()
    if (CMAKE_VERSION VERSION_LESS 4.4)
        # “注意: 包含文件: ” 的 UTF-8 字节按 GBK 解码后的字符（旧 CMake 的 ANSI 转码会还原成 UTF-8）
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "娉ㄦ剰: 鍖呭惈鏂囦欢: ")
    else()
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "${MKUI_SHOWINCLUDES_PREFIX}")
    endif()
else()
    if (WIN32)
        add_compile_options(-finput-charset=utf-8 -fexec-charset=utf-8)
    endif()
    add_compile_options(-Wall -Wextra -Werror=return-type)
endif()

add_subdirectory(imgui)
add_subdirectory(glad)
add_subdirectory(imgui_mk)

# apps/（如 passman）为可选应用层：目录就位时才接入（passman_core 仅 Release /MD 树存在）
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/CMakeLists.txt")
    add_subdirectory(apps)
endif()


add_subdirectory(test)

# ============ 最小消费方示例（SDK 入口形式：import std; import mkui;）============
add_executable(mkui_hello_modules examples/hello_modules/main.cpp)
set_target_properties(mkui_hello_modules PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_link_libraries(mkui_hello_modules PRIVATE imgui_mk)

# 窗口级布局示例：工具栏/编辑区/状态栏 + 锚点叠放（手动运行）
add_executable(mkui_window_layout_demo examples/window_layout/main.cpp)
set_target_properties(mkui_window_layout_demo PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_link_libraries(mkui_window_layout_demo PRIVATE imgui_mk)

# ============ 安装静态库包（find_package(mkui) 可发现）============
# 部署布局（模块化 SDK）：
#   share/mkui/modules/*.cppm      公开模块接口单元（消费方用自己的工具链生成 BMI）
#   lib/mkui.lib imgui.lib glad.lib 静态库
#   lib/cmake/mkui/mkuiConfig.cmake + mkuiTargets.cmake（导出 Mk::mkui / Mk::imgui / Mk::glad）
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
    FILE_SET api DESTINATION share/mkui/modules)

install(TARGETS imgui glad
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

# ============ 文档：cmake --install 一并装到 <prefix>/docs ============
# 布局：
#   docs/README.md                            顶层说明（构建 / 安装 / 消费方用法）
#   docs/tutorials/README.md + lessons/*.md   教学课程 13 课 + 2 附录（只装 markdown）
#   docs/test/README.md                       测试体系（一个文件 = 一个验证点）
#   docs/wg2/README.md                        wg2 控件层说明
#   docs/gallery/README.md                    画廊应用（apps/ 就位时）
# 只要库不要文档：-DMKUI_INSTALL_DOCS=OFF；单独装文档：cmake --install ... --component docs
option(MKUI_INSTALL_DOCS "安装文档到 <prefix>/docs（README + tutorials + 子系统说明）" ON)
if (MKUI_INSTALL_DOCS)
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        DESTINATION docs
        COMPONENT docs)
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/imgui-header-refactor.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/module-migration-report.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/module-migration-cookbook.md"
        DESTINATION docs/migration
        COMPONENT docs)

    # 教学课程：只装 README + lessons/*.md。
    # 不用 install(DIRECTORY ...)，因为 FILES_MATCHING 只过滤文件、目录照样创建，
    # 会把 tutorials/build、tutorials/out、tutorials/.vs 这些本地构建产物的空目录树带进包。
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tutorials/lessons")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/tutorials/README.md"
            DESTINATION docs/tutorials
            COMPONENT docs)
        file(GLOB MKUI_TUTORIAL_LESSONS CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/tutorials/lessons/*.md")
        if (MKUI_TUTORIAL_LESSONS)
            install(FILES ${MKUI_TUTORIAL_LESSONS}
                DESTINATION docs/tutorials/lessons
                COMPONENT docs)
        endif()
    endif()

    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/test/README.md"
        DESTINATION docs/test
        COMPONENT docs)
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/wg2/README.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/wg2/window-layout-requirements.md"
        DESTINATION docs/wg2
        COMPONENT docs)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/gallery/README.md")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/apps/gallery/README.md"
            DESTINATION docs/gallery
            COMPONENT docs)
    endif()

    message(STATUS "文档: cmake --install → <prefix>/docs（-DMKUI_INSTALL_DOCS=OFF 关闭）")
endif()