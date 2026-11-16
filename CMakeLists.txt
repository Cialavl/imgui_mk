cmake_minimum_required(VERSION 4.1.1)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(imgui_mk LANGUAGES  CXX)

# ============ 构建选项：静态运行库 + GLFW 源码依赖 ============
# /MT（Debug 为 /MTd）：静态库与可执行文件不依赖 MSVCP/VCRUNTIME 动态库。
option(MKUI_STATIC_RUNTIME "MSVC 静态运行库（/MT、/MTd）" ON)
if (MSVC AND MKUI_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# GLFW 直接源码依赖（默认 C:\Cpp_Libs\src\glfw-3.5.1）；找不到时回退 find_package(glfw3)。
option(MKUI_GLFW_FROM_SOURCE "从源码构建 GLFW" ON)
set(MKUI_GLFW_SOURCE_DIR "C:/Cpp_Libs/src/glfw-3.5.1" CACHE PATH "GLFW 源码目录")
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
    find_package(glfw3 REQUIRED)
    message(STATUS "GLFW: find_package(glfw3) ${glfw3_DIR}")
endif()

if (MSVC)
    add_compile_options(/Zc:preprocessor /utf-8 /DNOMINMAX /D_USE_MATH_DEFINES /EHsc /bigobj)

    # 依赖表：Ninja 以 msvc 模式解析 cl /showIncludes 输出建头文件依赖。
    # 坑：CMake 在中文 Windows 上自动探测该前缀时会把 cl 的 UTF-8 输出按 ANSI(GBK) 解码，
    # 得到双重编码的乱码前缀 → 依赖表为空 → 改头文件不重编 → 新旧头文件 ODR 混用（曾表现为 std::clamp 断言崩溃）。
    # 因此这里无条件用正确的 UTF-8 前缀覆盖；英文版 VS 可用 -DMKUI_SHOWINCLUDES_PREFIX="Note: including file: " 覆盖。
    if (NOT DEFINED CACHE{MKUI_SHOWINCLUDES_PREFIX})
        set(MKUI_SHOWINCLUDES_PREFIX "注意: 包含文件: " CACHE STRING "cl /showIncludes 前缀（随 VS 语言本地化）")
    endif()
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${MKUI_SHOWINCLUDES_PREFIX}")
else()
    if (WIN32)
        add_compile_options(-finput-charset=utf-8 -fexec-charset=utf-8)
    endif()
    add_compile_options(-Wall -Wextra -Werror=return-type)
endif()

add_subdirectory(imgui_mk)
add_subdirectory(imgui)
add_subdirectory(glad)

# apps/（如 passman）为可选应用层：目录就位时才接入（passman_core 仅 Release /MD 树存在）
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/CMakeLists.txt")
    add_subdirectory(apps)
endif()


add_subdirectory(test)

# ============ 安装到 C:\Cpp_Libs 的静态库包（find_package(mkui) 可发现）============
# 部署布局：
#   include/imgui_mk/...  include/Mainwindow.h ...   （三个目标的头文件树）
#   include/imgui/...  include/glad/...
#   lib/mkui.lib  lib/imgui.lib  lib/glad.lib
#   lib/cmake/mkui/mkuiConfig.cmake + mkuiTargets.cmake（导出 Mk::mkui / Mk::imgui / Mk::glad）
# 消费方：set(CMAKE_PREFIX_PATH "C:/Cpp_Libs/mkui") 后 find_package(mkui REQUIRED)；
# glfw3 与 Assimp 由消费方环境提供（与仓库自身一致）
include(CMakePackageConfigHelpers)
set(mkui_VERSION 0.1.0)

install(TARGETS imgui_mk imgui glad
    EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin)

install(DIRECTORY imgui_mk/include/ DESTINATION include)
install(DIRECTORY imgui/include/    DESTINATION include)
install(DIRECTORY glad/include/     DESTINATION include)

install(EXPORT mkuiTargets
    FILE mkuiTargets.cmake
    NAMESPACE Mk::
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