cmake_minimum_required(VERSION 3.21)

project(DiffChecker VERSION 1.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
  message(FATAL_ERROR "DiffChecker is a Win32 application and only builds for Windows.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the C++ runtime statically so the .exe runs without the VC++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(project_options INTERFACE)
target_compile_definitions(project_options INTERFACE
  UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
if(MSVC)
  target_compile_options(project_options INTERFACE /W4 /permissive- /utf-8)
else()
  target_compile_options(project_options INTERFACE -Wall -Wextra)
  target_link_options(project_options INTERFACE -static -municode)
endif()

# Comparison logic, with no UI code, so the tests can use it.
add_library(diffcore STATIC
  src/core/comparison.cpp src/core/comparison.hpp
  src/core/diff_engine.cpp src/core/diff_engine.hpp
  src/core/text_file.cpp src/core/text_file.hpp)
# Project headers are included relative to src/, wherever the including file is.
target_include_directories(diffcore PUBLIC src)
target_link_libraries(diffcore PUBLIC project_options user32)

add_executable(DiffChecker WIN32
  main.cpp
  src/platform/win32/diff_view.cpp src/platform/win32/diff_view.hpp
  src/platform/win32/main_window.cpp src/platform/win32/main_window.hpp
  src/platform/win32/win32_util.hpp
  res/app.rc)
target_link_libraries(DiffChecker PRIVATE diffcore gdi32 comctl32 comdlg32 shell32)
if(MSVC)
  # res/app.rc already embeds the manifest.
  target_link_options(DiffChecker PRIVATE /MANIFEST:NO)
endif()

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_output LANGUAGES CXX)
if(ipo_supported AND MSVC)
  set_target_properties(diffcore DiffChecker PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(diffcore_tests tests/diffcore_tests.cpp)
  target_link_libraries(diffcore_tests PRIVATE diffcore)
  add_test(NAME diffcore_tests COMMAND diffcore_tests)
endif()
