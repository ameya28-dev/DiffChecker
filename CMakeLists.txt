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

# Syntax highlighting for many languages. See third_party/lexilla/README.md.
file(GLOB lexilla_sources CONFIGURE_DEPENDS third_party/lexilla/lexers/*.cxx third_party/lexilla/lexlib/*.cxx)
add_library(lexilla STATIC ${lexilla_sources})
set(lexilla_include third_party/lexilla/include third_party/lexilla/lexlib)
target_include_directories(lexilla PRIVATE ${lexilla_include})
target_include_directories(lexilla SYSTEM INTERFACE ${lexilla_include})
target_compile_options(lexilla PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/W0,-w>)
if(MSVC)
  target_compile_options(lexilla PRIVATE /utf-8 /MP)
  # Prefer small code: the app is 13% smaller, and colouring only 5% slower. With GCC it would be 40% slower.
  target_compile_options(lexilla PRIVATE $<$<NOT:$<CONFIG:Debug>>:/Os>)
endif()

# Comparison logic. No UI or operating system calls, so it builds and is tested on every platform.
add_library(diffcore STATIC
  src/core/comparison.cpp src/core/comparison.hpp
  src/core/diff_engine.cpp src/core/diff_engine.hpp
  src/core/highlighter.cpp src/core/highlighter.hpp
  src/core/languages.cpp src/core/languages.hpp
  src/core/text_decoding.cpp src/core/text_decoding.hpp
  src/core/unicode.cpp src/core/unicode.hpp src/core/unicode_tables.hpp)
# Project headers are included relative to src/, wherever the including file is.
target_include_directories(diffcore PUBLIC src)
target_link_libraries(diffcore PUBLIC project_options PRIVATE lexilla)

# What the app does on every platform, apart from its windows. No operating system calls here either.
add_library(diffapp STATIC
  src/app/canvas.hpp
  src/app/diff_viewer.cpp src/app/diff_viewer.hpp
  src/app/documents.cpp src/app/documents.hpp
  src/app/editor_colors.cpp src/app/editor_colors.hpp
  src/app/theme.cpp src/app/theme.hpp)
target_link_libraries(diffapp PUBLIC diffcore)

# The app. macOS has no UI yet, so only the shared code and its tests are built there.
if(WIN32)
  enable_language(RC)
  add_executable(DiffChecker WIN32
    main.cpp
    src/platform/win32/dark_mode.cpp src/platform/win32/dark_mode.hpp
    src/platform/win32/diff_view.cpp src/platform/win32/diff_view.hpp
    src/platform/win32/file_reader.cpp src/platform/win32/file_reader.hpp
    src/platform/win32/main_window.cpp src/platform/win32/main_window.hpp
    src/platform/win32/settings.cpp src/platform/win32/settings.hpp
    src/platform/win32/text_editor.cpp src/platform/win32/text_editor.hpp
    src/platform/win32/win32_util.hpp
    src/platform/win32/windows_api.hpp
    res/app.rc)
  target_compile_definitions(DiffChecker PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_link_libraries(DiffChecker PRIVATE diffapp user32 gdi32 comctl32 comdlg32 shell32 advapi32 uxtheme dwmapi)
  if(MSVC)
    # res/app.rc already embeds the manifest.
    target_link_options(DiffChecker PRIVATE /MANIFEST:NO)
  else()
    target_link_options(DiffChecker PRIVATE -static -municode)
  endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig)
  if(PkgConfig_FOUND)
    pkg_check_modules(GTK4 IMPORTED_TARGET gtk4>=4.10)
  endif()
  if(GTK4_FOUND)
    add_executable(DiffChecker
      main.cpp
      src/platform/linux/appearance.cpp src/platform/linux/appearance.hpp
      src/platform/linux/application.cpp src/platform/linux/application.hpp
      src/platform/linux/choice_button.cpp src/platform/linux/choice_button.hpp
      src/platform/linux/diff_view.cpp src/platform/linux/diff_view.hpp
      src/platform/linux/gtk_util.hpp
      src/platform/linux/main_window.cpp src/platform/linux/main_window.hpp
      src/platform/linux/text_editor.cpp src/platform/linux/text_editor.hpp
      src/platform/unix/file_reader.cpp src/platform/unix/file_reader.hpp)
    target_link_libraries(DiffChecker PRIVATE diffapp PkgConfig::GTK4)
  else()
    message(WARNING "The app needs GTK 4.10 or later and pkg-config, so only the shared code is built. Install:\n"
      "  Arch:            sudo pacman -Syu gtk4 pkgconf\n"
      "  Debian, Ubuntu:  sudo apt install libgtk-4-dev pkg-config\n"
      "  Fedora:          sudo dnf install gtk4-devel pkgconf")
  endif()
endif()

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_output LANGUAGES CXX)
if(ipo_supported AND MSVC)
  set_target_properties(lexilla diffcore diffapp DiffChecker PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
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
  # The project file describes Windows. Each platform's UI is a program of its own, so check only the one built here.
  # cppcheck's own GTK description is left out: it reports GTK's checked casts as unsafe C casts.
  if(WIN32)
    set(cppcheck_platform -isrc/platform/linux -isrc/platform/unix)
  else()
    set(cppcheck_platform -isrc/platform/win32 -U_WIN32 --platform=unix64)
  endif()
  add_custom_target(cppcheck
    COMMAND ${CPPCHECK} --project=diffchecker.cppcheck ${cppcheck_platform}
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
    set(tidy_sources src/app/diff_viewer.cpp src/app/documents.cpp src/app/editor_colors.cpp src/app/theme.cpp
      src/core/comparison.cpp src/core/diff_engine.cpp src/core/highlighter.cpp src/core/languages.cpp
      src/core/text_decoding.cpp src/core/unicode.cpp tests/diffapp_tests.cpp tests/diffcore_tests.cpp)
    set(tidy_flags -std=c++20 -Isrc -Itests -isystem third_party/lexilla/include -isystem third_party/lexilla/lexlib)
    if(WIN32)
      list(APPEND tidy_sources main.cpp src/platform/win32/dark_mode.cpp src/platform/win32/diff_view.cpp
        src/platform/win32/file_reader.cpp src/platform/win32/main_window.cpp src/platform/win32/settings.cpp
        src/platform/win32/text_editor.cpp)
      list(APPEND tidy_flags -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00)
    elseif(GTK4_FOUND)
      list(APPEND tidy_sources main.cpp src/platform/linux/appearance.cpp src/platform/linux/application.cpp
        src/platform/linux/choice_button.cpp src/platform/linux/diff_view.cpp src/platform/linux/main_window.cpp
        src/platform/linux/text_editor.cpp src/platform/unix/file_reader.cpp)
      list(APPEND tidy_flags ${GTK4_CFLAGS})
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
