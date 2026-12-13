cmake_minimum_required(VERSION 4.5)
project(mkui_examples LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/utf-8 /Zc:preprocessor /DNOMINMAX /EHsc /bigobj)
find_package(mkui CONFIG REQUIRED)

include(targets.cmake)
mkui_add_examples("" Mk::mkui)
