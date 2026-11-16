file(GLOB_RECURSE srcs CONFIGURE_DEPENDS src/*.cpp include/*.h)
add_library(imgui_mk STATIC ${srcs})
target_include_directories(imgui_mk PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(imgui_mk PUBLIC imgui)
target_link_libraries(imgui_mk PUBLIC glad)

# 头文件含中文与 windows.h 宏：把编译要求传递给包消费者（find_package(Mk::mkui)）
if (MSVC)
    target_compile_options(imgui_mk PUBLIC /utf-8 /Zc:preprocessor /DNOMINMAX /D_USE_MATH_DEFINES)
endif()
