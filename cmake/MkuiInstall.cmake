include(CMakePackageConfigHelpers)
set(mkui_package_dir lib/cmake/mkui)

install(TARGETS imgui_mk
    EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
    FILE_SET api DESTINATION share/mkui/modules
    CXX_MODULES_BMI DESTINATION "lib/mkui/bmi/$<CONFIG>")

install(FILES imgui/LICENSE.txt DESTINATION share/mkui/licenses/imgui)
install(TARGETS imgui
    EXPORT mkuiTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin)

install(EXPORT mkuiTargets
    FILE mkuiTargets.cmake
    NAMESPACE Mk::
    CXX_MODULES_DIRECTORY modules
    DESTINATION "${mkui_package_dir}")

configure_package_config_file(
    "${CMAKE_CURRENT_LIST_DIR}/mkuiConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfig.cmake"
    INSTALL_DESTINATION "${mkui_package_dir}")

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/mkuiConfigVersion.cmake"
    DESTINATION "${mkui_package_dir}")

# 安装脚本按 SDK 目录结构改写文档链接。
option(MKUI_INSTALL_DOCS "安装 MKUI 文档和教程" ON)
if (MKUI_INSTALL_DOCS)
    install(SCRIPT "${CMAKE_CURRENT_LIST_DIR}/install_docs.cmake" COMPONENT docs)
endif()
