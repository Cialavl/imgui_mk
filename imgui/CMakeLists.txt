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

find_package(Assimp REQUIRED)
target_link_libraries(imgui PUBLIC assimp::assimp)



target_include_directories(imgui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
