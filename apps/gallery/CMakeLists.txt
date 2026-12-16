# 只有主模块公开 gallery::run()。页面和实现分区留在应用内部。
file(GLOB parts CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/gallery_*.cppm"
    "${CMAKE_CURRENT_SOURCE_DIR}/pages/*.cppm")
mkui_add_program(gallery SOURCES src/main.cpp src/gallery_run.cpp ${parts})
target_sources(gallery PUBLIC FILE_SET api TYPE CXX_MODULES FILES modules/mkui_gallery.cppm)
install(TARGETS gallery RUNTIME DESTINATION bin COMPONENT Gallery EXCLUDE_FROM_ALL)
