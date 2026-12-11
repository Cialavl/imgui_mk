file(GLOB_RECURSE srcs CONFIGURE_DEPENDS src/*.cpp include/*.h)
add_library(glad STATIC ${srcs})
# 模块化迁移后 glad 头文件只在 mkui 实现单元内部使用，不随 SDK 安装/导出
target_include_directories(glad PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)