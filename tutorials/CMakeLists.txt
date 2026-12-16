cmake_minimum_required(VERSION 4.5)
project(mkui_tutorials LANGUAGES CXX)

include(../cmake/MkuiProject.cmake)
find_package(mkui CONFIG REQUIRED)
message(STATUS "MKUI SDK: ${mkui_DIR}")

# tutorialNN_*.cpp 只和同编号的 lessonNN.cppm 组成一个目标。
file(GLOB starters CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tutorial[0-9][0-9]_*.cpp")
foreach(starter IN LISTS starters)
    get_filename_component(filename "${starter}" NAME)
    string(REGEX MATCH "^tutorial([0-9][0-9])_" match "${filename}")
    set(number "${CMAKE_MATCH_1}")
    mkui_add_program(tutorial${number} SOURCES "${starter}" "modules/lesson${number}.cppm")
endforeach()
