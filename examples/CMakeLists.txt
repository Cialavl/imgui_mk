cmake_minimum_required(VERSION 4.5)
project(mkui_examples LANGUAGES CXX)

include(../cmake/MkuiProject.cmake)
find_package(mkui CONFIG REQUIRED)
message(STATUS "MKUI SDK: ${mkui_DIR}")

include(targets.cmake)
mkui_add_examples("")
