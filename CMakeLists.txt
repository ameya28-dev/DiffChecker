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

# What the app does on every platform, apart from its windows. No operating system calls here either.
add_library(diffapp STATIC
  src/app/canvas.hpp
  src/app/diff_viewer.cpp src/app/diff_viewer.hpp
  src/app/documents.cpp src/app/documents.hpp)
target_link_libraries(diffapp PUBLIC diffcore)

# The app. Linux and macOS have no UI yet, so only the shared code and its tests are built there.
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
  target_link_libraries(DiffChecker PRIVATE diffapp user32 gdi32 comctl32 comdlg32 shell32)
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
  set_target_properties(diffcore diffapp DiffChecker PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

include(CTest)
if(BUILD_TESTING)
  foreach(library IN ITEMS diffcore diffapp)
    add_executable(${library}_tests tests/${library}_tests.cpp tests/check.hpp)
    target_include_directories(${library}_tests PRIVATE tests)
    target_link_libraries(${library}_tests PRIVATE ${library})
    if(MINGW)
      target_link_options(${library}_tests PRIVATE -static)
    endif()
    add_test(NAME ${library}_tests COMMAND ${library}_tests)
  endforeach()
endif()

# Static analysis: cmake --build --preset x64-debug --target cppcheck
find_program(CPPCHECK cppcheck HINTS "$ENV{ProgramFiles}/Cppcheck")
if(CPPCHECK)
  add_custom_target(cppcheck
    COMMAND ${CPPCHECK} --project=diffchecker.cppcheck
      --std=c++20 --enable=all --inconclusive --check-level=exhaustive --inline-suppr --quiet
      --error-exitcode=1
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running cppcheck"
    VERBATIM)
endif()

# Static analysis: cmake --build --preset x64-debug --target clang-tidy --parallel
# .clang-tidy defines a custom check, which needs version 22. Visual Studio's own copy is used if none is on PATH.
find_program(CLANG_TIDY clang-tidy HINTS "${CMAKE_GENERATOR_INSTANCE}/VC/Tools/Llvm/x64/bin")
if(CLANG_TIDY)
  execute_process(COMMAND ${CLANG_TIDY} --version OUTPUT_VARIABLE clang_tidy_version)
  string(REGEX MATCH "version ([0-9]+)" clang_tidy_version "${clang_tidy_version}")
  if(CMAKE_MATCH_1 GREATER_EQUAL 22)
    set(tidy_sources src/app/diff_viewer.cpp src/app/documents.cpp src/core/comparison.cpp src/core/diff_engine.cpp src/core/text_decoding.cpp
      src/core/unicode.cpp tests/diffapp_tests.cpp tests/diffcore_tests.cpp)
    set(tidy_flags -std=c++20 -Isrc -Itests)
    if(WIN32)
      list(APPEND tidy_sources main.cpp src/platform/win32/diff_view.cpp src/platform/win32/file_reader.cpp
        src/platform/win32/main_window.cpp)
      list(APPEND tidy_flags -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00)
    endif()
    # One target per file, so that --parallel checks them at the same time.
    add_custom_target(clang-tidy)
    foreach(source IN LISTS tidy_sources)
      get_filename_component(name ${source} NAME_WE)
      add_custom_target(clang-tidy-${name}
        COMMAND ${CLANG_TIDY} --experimental-custom-checks --quiet ${source} -- ${tidy_flags}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Running clang-tidy on ${source}"
        VERBATIM)
      add_dependencies(clang-tidy clang-tidy-${name})
    endforeach()
  else()
    message(STATUS "The clang-tidy target needs clang-tidy 22 or later; ${CLANG_TIDY} is older")
  endif()
endif()
