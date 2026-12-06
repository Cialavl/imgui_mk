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
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        DESTINATION docs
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
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/imgui_mk/include/imgui_mk/ui/wg2/README.md"
        DESTINATION docs/wg2
        COMPONENT docs)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/gallery/README.md")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/apps/gallery/README.md"
            DESTINATION docs/gallery
            COMPONENT docs)
    endif()

    message(STATUS "文档: cmake --install → <prefix>/docs（-DMKUI_INSTALL_DOCS=OFF 关闭）")
endif()
