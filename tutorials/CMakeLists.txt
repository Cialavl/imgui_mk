cmake_minimum_required(VERSION 3.25)
project(mkui_tutorials LANGUAGES CXX)

# mkui 教程程序（独立工程）：通过 find_package(mkui) 使用已安装的 mkui 包，
# 不再依赖 imgui_mk 源码树。
#
# 依赖默认就位（本机安装习惯）：
#   mkui  -> C:/Cpp_Libs/mt/lib/Release/mkui（cmake --install ... --prefix C:/Cpp_Libs/mt/lib/Release/mkui）
#   glfw3 -> C:/Program Files/glfw3
#   Assimp-> C:/Program Files (x86)/Assimp
# 换机器或换目录时用 -DMKUI_ROOT=... / -DGLFW3_ROOT=... / -DASSIMP_ROOT=... 覆盖即可。
#
# 注意：mkui 包是单一配置（Release）安装的，这里默认也用 Release，避免 CRT 不匹配（/MD vs /MDd）。

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

if (MSVC)
    add_compile_options(/Zc:preprocessor /utf-8 /DNOMINMAX /D_USE_MATH_DEFINES /EHsc /bigobj)
endif ()

# ---- 依赖定位：默认使用本机安装位置，可用 -Dxxx_ROOT=... 覆盖 ----
set(MKUI_ROOT   "C:/Cpp_Libs/mt/lib/Release/mkui" CACHE PATH "mkui 安装前缀（含 lib/cmake/mkui）")
set(GLFW3_ROOT  "C:/Program Files/glfw3"          CACHE PATH "glfw3 安装前缀（含 lib/cmake/glfw3）")
set(ASSIMP_ROOT "C:/Program Files (x86)/Assimp"   CACHE PATH "Assimp 安装前缀（含 lib/cmake/assimp-*）")
list(APPEND CMAKE_PREFIX_PATH "${MKUI_ROOT}" "${GLFW3_ROOT}" "${ASSIMP_ROOT}")

# mkui 包：mkuiConfig.cmake 内部已 find_dependency(glfw3 / Assimp)
find_package(mkui REQUIRED)
message(STATUS "mkui package: ${mkui_DIR}")

# 每课一个可执行文件：tutorial00..13 / tutorial99
file(GLOB tutorial_srcs CONFIGURE_DEPENDS src/*.cpp)
foreach(src ${tutorial_srcs})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE Mk::mkui)
endforeach ()
