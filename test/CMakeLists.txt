# 由顶层 BUILD_TESTING 控制整个测试目录。
find_package(GTest CONFIG REQUIRED)

add_library(mkui_test_support STATIC src/mkui_test_support_impl.cpp)
target_sources(mkui_test_support PUBLIC FILE_SET CXX_MODULES FILES modules/mkui_test_support.cppm)
target_link_libraries(mkui_test_support PUBLIC Mk::mkui PRIVATE imgui)
mkui_intellisense(mkui_test_support)

# *_test.cpp 都是模块实现单元，直接编入可执行文件以保留 GoogleTest 的静态注册。
file(GLOB unit_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
mkui_add_program(unit_tests
    SOURCES modules/mkui_tests.cppm ${unit_sources}
    LIBS mkui_test_support GTest::gtest_main SDL3::SDL3-static Vulkan::Vulkan)

mkui_add_program(mkui_smoke
    SOURCES modules/mkui_smoke.cppm smoke.cpp smoke_main.cpp
    LIBS mkui_test_support)
add_test(NAME mkui_smoke COMMAND mkui_smoke)

# 微基准仅供手动采样。
mkui_add_program(wg2_bench
    SOURCES modules/mkui_bench.cppm bench_wg2.cpp bench_acceptance.cpp bench_main.cpp
    LIBS mkui_test_support SDL3::SDL3-static Vulkan::Vulkan)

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
