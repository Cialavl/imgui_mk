# wg2 测试整合：C++23 模块（mkui_tests）+ 测试夹具模块（mkui_test_support）+ gtest
#
# 用例文件是模块 mkui_tests 的实现单元（首行 `module mkui_tests;`），对象文件直接编入
# unit_tests 可执行文件，保持 GoogleTest 的静态注册。

include(CTest)
if(BUILD_TESTING)
    # gtest 来源：优先本机已安装包（C:/Cpp_Libs/mt/lib/Release/gtest，Release /MT）。
    set(MKUI_GTEST_ROOT "C:/Cpp_Libs/mt/lib/Release/gtest" CACHE PATH "本机 GTest 包前缀（含 lib/cmake/GTest）")

    set(_mkui_gtest_local_ok TRUE)
    if (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_CONFIGURATION_TYPES)
        set(_mkui_gtest_local_ok FALSE)
    endif()
    if (_mkui_gtest_local_ok)
        find_package(GTest CONFIG QUIET PATHS "${MKUI_GTEST_ROOT}" NO_DEFAULT_PATH)
    endif()

    if (GTest_FOUND)
        message(STATUS "gtest: 本机包 ${GTest_DIR}（不下载）")
    else()
        message(STATUS "gtest: FetchContent 源码（本机包未命中）")
        include(FetchContent)
        set(INSTALL_GTEST OFF CACHE BOOL "gtest install off (mkui package)" FORCE)
        FetchContent_Declare(googletest
            URL https://github.com/google/googletest/releases/download/v1.16.0/googletest-1.16.0.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(googletest)
    endif()

    # —— 测试夹具模块：离线上下文/帧驱动/输入注入 ——
    add_library(mkui_test_support STATIC)
    target_sources(mkui_test_support
        PUBLIC
            FILE_SET api TYPE CXX_MODULES
            FILES modules/mkui_test_support.cppm
        PRIVATE
            src/mkui_test_support_impl.cpp)
    set_target_properties(mkui_test_support PROPERTIES
        CXX_SCAN_FOR_MODULES ON
        EXPORT_NAME test_support)
    target_compile_features(mkui_test_support PUBLIC cxx_std_23)
    target_link_libraries(mkui_test_support PUBLIC imgui_mk PRIVATE imgui glad)

    # —— 用例模块：测试分层（浅 → 深）——
    set(unit_srcs
        # 第 0 层：基础类型与静态路径
        wg2_core_test.cpp
        # 第一层：单个组件
        wg2_components_basic_test.cpp
        wg2_components_input_test.cpp
        wg2_components_display_test.cpp
        wg2_components_color_test.cpp
        wg2_extended_atoms_test.cpp
        wg2_components_decorator_test.cpp
        wg2_components_menu_popup_test.cpp
        wg2_popup_tab_test.cpp
        wg2_scopes_test.cpp
        wg2_multiselect_test.cpp
        wg2_components_table_test.cpp
        wg2_table_selection_test.cpp
        wg2_components_text_ellipsis_test.cpp
        # 第二层：布局组合
        wg2_layout_vbox_test.cpp
        wg2_layout_hbox_test.cpp
        wg2_layout_grid_wrap_test.cpp
        wg2_layout_nested_test.cpp
        wg2_layout_helpers_test.cpp
        # 第三层：消息循环
        wg2_loop_input_test.cpp
        wg2_loop_frame_test.cpp
        # 第四层：组件间通信
        wg2_comm_binding_test.cpp
        wg2_comm_dynamic_test.cpp
        wg2_comm_engine_test.cpp
        # 窗口层
        wg2_window_ui_test.cpp
        wg2_nav_test.cpp
        wg2_p0_test.cpp
        wg2_p1_test.cpp
        wg2_p2_test.cpp
        wg2_p3_test.cpp
        wg2_p4_test.cpp
        wg2_p5_test.cpp
        # 窗口级布局（docs/wg2/window-layout-requirements.md）
        wg2_window_layout_test.cpp
        # 其它模块
        mk_string_test.cpp)

    add_executable(unit_tests)
    target_sources(unit_tests
        PUBLIC
            FILE_SET api TYPE CXX_MODULES
            FILES modules/mkui_tests.cppm
        PRIVATE
            ${unit_srcs})
    set_target_properties(unit_tests PROPERTIES CXX_SCAN_FOR_MODULES ON)
    target_compile_features(unit_tests PUBLIC cxx_std_23)
    target_link_libraries(unit_tests PRIVATE imgui_mk mkui_test_support GTest::gtest_main)

    # 模块化冒烟程序（离线上下文，验证 import mkui + 夹具模块 + 布局/控件链路）
    add_executable(mkui_smoke)
    target_sources(mkui_smoke
        PUBLIC
            FILE_SET api TYPE CXX_MODULES
            FILES modules/mkui_smoke.cppm
        PRIVATE
            smoke.cpp smoke_main.cpp)
    set_target_properties(mkui_smoke PROPERTIES CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(mkui_smoke PRIVATE imgui_mk mkui_test_support)
    add_test(NAME mkui_smoke COMMAND mkui_smoke)

    # 微基准（不进 ctest，手动运行）：bench_wg2.cpp 是模块 mkui_bench 的实现单元
    add_executable(wg2_bench)
    target_sources(wg2_bench
        PUBLIC
            FILE_SET api TYPE CXX_MODULES
            FILES modules/mkui_bench.cppm
        PRIVATE
            bench_wg2.cpp bench_main.cpp)
    set_target_properties(wg2_bench PROPERTIES CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(wg2_bench PRIVATE imgui_mk mkui_test_support)

    add_test(NAME unit_tests COMMAND unit_tests)
    foreach(suite Wg2Core Wg2Component Wg2Layout Wg2Loop Wg2Comm Wg2Window)
        add_test(NAME ${suite} COMMAND unit_tests --gtest_filter=${suite}.*)
    endforeach()
endif()