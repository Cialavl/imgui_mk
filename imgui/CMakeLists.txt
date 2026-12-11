file(GLOB_RECURSE srcs CONFIGURE_DEPENDS src/*.cpp src/*.c include/*.h)
add_library(imgui STATIC ${srcs})
if (MKUI_GLFW_BUILT_FROM_SOURCE)
    # 构建树：源码 GLFW target；安装导出：消费方 find_package(glfw3) 提供 glfw
    target_link_libraries(imgui PUBLIC
        $<BUILD_INTERFACE:glfw>
        $<INSTALL_INTERFACE:glfw3>)   # 导出为包名；mkuiConfig 里映射到 glfw target
else()
    find_package(glfw3 REQUIRED)
    target_link_libraries(imgui PUBLIC glfw)
endif()

# Assimp：本仓库 imgui 源码里没有任何 #include <assimp/...>（历史遗留的链接项）。
# 因此按**可选依赖**处理：本机装了就连（2026-12-08 已装 6.0.6 静态 /MT 到 C:/Cpp_Libs/mt/lib/Release/assimp），
# 没装也能 configure 通过（换机器时不必先装 Assimp）。
# 需要强制要求时：-DCMAKE_REQUIRE_FIND_PACKAGE_Assimp=ON（CMake 标准开关）。
find_package(Assimp CONFIG QUIET)
if (Assimp_FOUND)
    target_link_libraries(imgui PUBLIC assimp::assimp)
    message(STATUS "Assimp: ${Assimp_DIR}")
else()
    message(STATUS "Assimp: 未找到，跳过（imgui 源码未使用 Assimp）")
endif()



# 模块化迁移后 imgui 头文件只在 mkui 实现单元内部使用，不随 SDK 安装/导出
target_include_directories(imgui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)