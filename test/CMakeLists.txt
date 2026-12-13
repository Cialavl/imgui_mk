# wg2 测试整合：C++23 模块（mkui_tests）+ 测试夹具模块（mkui_test_support）+ gtest
#
# 用例文件是模块 mkui_tests 的实现单元（首行 `module mkui_tests;`），对象文件直接编入
# unit_tests 可执行文件，保持 GoogleTest 的静态注册。

if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)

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
    target_link_libraries(mkui_test_support PUBLIC imgui_mk PRIVATE imgui)

    # —— 用例模块：测试分层（浅 → 深）——
    set(unit_srcs
        # 第 0 层：基础类型与静态路径
        wg2_core_test.cpp
        wg2_builder_test.cpp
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
        wg2_window_post_test.cpp
        wg2_window_post_native_test.cpp
        wg2_native_acceptance_test.cpp
        # 窗口层
        wg2_nav_test.cpp
        wg2_p0_test.cpp
        wg2_p1_test.cpp
        wg2_p2_test.cpp
        wg2_p3_test.cpp
        wg2_p4_test.cpp
        wg2_p5_test.cpp
        # 窗口级布局（docs/mkui-design.md#layout）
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
    target_link_libraries(unit_tests PRIVATE imgui_mk mkui_test_support GTest::gtest_main SDL3::SDL3-static Vulkan::Vulkan)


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
            bench_wg2.cpp bench_acceptance.cpp bench_main.cpp)
    set_target_properties(wg2_bench PROPERTIES CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(wg2_bench PRIVATE imgui_mk mkui_test_support SDL3::SDL3-static Vulkan::Vulkan)

    # 每组只注册一次。GoogleTest 1.14 在过滤器匹配不到用例时仍返回 0。
    foreach(suite MkString MkStringDeathTest Wg2Builder Wg2Core Wg2Component Wg2Layout
                  Wg2Loop Wg2Comm Wg2Post Wg2PostCapacity Wg2Properties
                  Wg2Nav Wg2P0 Wg2P1 Wg2P2 Wg2P3 Wg2P4 Wg2P5)
        add_test(NAME ${suite} COMMAND unit_tests --gtest_filter=${suite}.*)
        set_tests_properties(${suite} PROPERTIES LABELS unit_tests FAIL_REGULAR_EXPRESSION "Running 0 tests")
    endforeach()
    option(MKUI_REGISTER_NATIVE_TESTS "在 CTest 中登记需要桌面和 Vulkan 的开窗用例" OFF)
    if(WIN32 AND MKUI_REGISTER_NATIVE_TESTS)
        add_test(NAME Wg2PostNative COMMAND unit_tests --gtest_filter=Wg2PostNative.*:Wg2Acceptance.*)
        set_tests_properties(Wg2PostNative PROPERTIES TIMEOUT 90 LABELS integration FAIL_REGULAR_EXPRESSION "Running 0 tests")
    endif()
endif()
