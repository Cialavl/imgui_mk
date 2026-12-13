# 主接口只暴露 gallery::run()。内部实现分区与页面按依赖关系编译。
add_executable(gallery src/main.cpp src/gallery_run.cpp)
target_sources(gallery
    PUBLIC FILE_SET api TYPE CXX_MODULES FILES modules/mkui_gallery.cppm
    PRIVATE FILE_SET parts TYPE CXX_MODULES FILES
        modules/gallery_actions.cppm
        modules/gallery_glyphs.cppm
        modules/gallery_app.cppm
        modules/gallery_inspector.cppm
        modules/gallery_snippets.cppm
        modules/gallery_content.cppm
        pages/layout.cppm
        pages/foundation.cppm
        pages/atoms.cppm
        pages/containers.cppm
        pages/application.cppm
        modules/gallery_pages.cppm
        modules/gallery_screen.cppm
        modules/gallery_smoke.cppm)
set_target_properties(gallery PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_compile_features(gallery PUBLIC cxx_std_23)
target_link_libraries(gallery PRIVATE imgui_mk)
install(TARGETS gallery RUNTIME DESTINATION bin COMPONENT Gallery EXCLUDE_FROM_ALL)
