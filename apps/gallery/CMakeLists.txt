# mkui 控件画廊：C++23 模块应用（mkui_gallery）
# main.cpp 是普通启动翻译单元（import mkui_gallery;），页面/菜单/窗口都是模块实现单元。
file(GLOB gallery_srcs CONFIGURE_DEPENDS src/*.cpp)

add_executable(gallery)
target_sources(gallery
    PUBLIC
        FILE_SET api TYPE CXX_MODULES
        FILES
            modules/mkui_gallery.cppm
            modules/gallery_app.cppm
            modules/gallery_content.cppm
            modules/gallery_pages.cppm
            modules/gallery_snippets.cppm
    PRIVATE
        ${gallery_srcs})
set_target_properties(gallery PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_compile_features(gallery PUBLIC cxx_std_23)
target_include_directories(gallery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(gallery PRIVATE imgui_mk)