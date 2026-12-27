# Diff Checker

A small, offline text comparison tool for Windows 10 and 11, written in C++20 with the plain Win32 API.
It has no third-party dependencies. It only reads files, never changes them, and never uses the network.

## Build

You need Visual Studio with the "Desktop development with C++" workload, and CMake 3.21 or later.
Visual Studio 2026 (version 18) needs CMake 4.2 or later; the copy bundled with it is new enough.

    cmake --preset x64
    cmake --build --preset x64-release
    ctest --preset x64-release

The app is then at `out/build/x64/Release/DiffChecker.exe`. MSVC does not need to be on PATH.

If `cmake` is not found, run the commands from "x64 Native Tools Command Prompt for VS", or open the
folder in Visual Studio or CLion.

### Linux and macOS

There is no app for these yet. The comparison code and its tests build with GCC or Clang:

    cmake --preset unix-debug
    cmake --build --preset unix-debug
    ctest --preset unix-debug

## Use

    DiffChecker.exe [left-file [right-file]]

| Key | Action |
| --- | --- |
| F5 | Compare |
| Esc | Back to editing |
| F7 / F8 | Previous / next difference |
| Ctrl+1 / Ctrl+2 | Open the left / right file |
