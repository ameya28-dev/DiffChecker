cmake_minimum_required(VERSION 3.21)

project(DiffChecker VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the C++ runtime statically so the .exe runs without the VC++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(project_options INTERFACE)
if(MSVC)
  target_compile_options(project_options INTERFACE /W4 /permissive- /utf-8)
else()
  target_compile_options(project_options INTERFACE -Wall -Wextra)
endif()

# Comparison logic. No UI or operating system calls, so it builds and is tested on every platform.
add_library(diffcore STATIC
  src/core/comparison.cpp src/core/comparison.hpp
  src/core/diff_engine.cpp src/core/diff_engine.hpp
  src/core/text_decoding.cpp src/core/text_decoding.hpp
  src/core/unicode.cpp src/core/unicode.hpp src/core/unicode_tables.hpp)
# Project headers are included relative to src/, wherever the including file is.
target_include_directories(diffcore PUBLIC src)
target_link_libraries(diffcore PUBLIC project_options)

# The app. Linux and macOS have no UI yet, so only the core and its tests are built there.
if(WIN32)
  enable_language(RC)
  add_executable(DiffChecker WIN32
    main.cpp
    src/platform/win32/diff_view.cpp src/platform/win32/diff_view.hpp
    src/platform/win32/file_reader.cpp src/platform/win32/file_reader.hpp
    src/platform/win32/main_window.cpp src/platform/win32/main_window.hpp
    src/platform/win32/win32_util.hpp
    src/platform/win32/windows_api.hpp
    res/app.rc)
  target_compile_definitions(DiffChecker PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_link_libraries(DiffChecker PRIVATE diffcore user32 gdi32 comctl32 comdlg32 shell32)
  if(MSVC)
    # res/app.rc already embeds the manifest.
    target_link_options(DiffChecker PRIVATE /MANIFEST:NO)
  else()
    target_link_options(DiffChecker PRIVATE -static -municode)
  endif()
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
  if(MINGW)
    target_link_options(diffcore_tests PRIVATE -static)
  endif()
  add_test(NAME diffcore_tests COMMAND diffcore_tests)
endif()

# Static analysis: cmake --build --preset x64-debug --target cppcheck
find_program(CPPCHECK cppcheck HINTS "$ENV{ProgramFiles}/Cppcheck")
if(CPPCHECK)
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/cppcheck)
  add_custom_target(cppcheck
    COMMAND ${CPPCHECK} --project=diffchecker.cppcheck --cppcheck-build-dir=${CMAKE_BINARY_DIR}/cppcheck
      --std=c++20 --enable=all --inconclusive --check-level=exhaustive --inline-suppr --quiet
      --error-exitcode=1
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running cppcheck"
    VERBATIM)
endif()
