# Diff Checker

Lightweight, offline Windows diff tool. C++20, plain Win32 API, built with MSVC through CMake.

## Commands

- Configure: `cmake --preset x64`
- Build: `cmake --build --preset x64-debug` (or `x64-release`)
- Test: `ctest --preset x64-debug`
- Run: `out/build/x64/Debug/DiffChecker.exe [left-file [right-file]]`

`cl` does not need to be on PATH; CMake's Visual Studio generator finds it. If `cmake` is missing or too
old for the installed Visual Studio, use the bundled one under
`<VS install>/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/`.

## Layout

- `src/diff_engine`: Myers diff on integer ids. No Windows or text knowledge.
- `src/comparison`: lines, options, row pairing, word highlights, unified diff output.
- `src/text_file`: reading files, detecting encodings and line endings.
- `src/diff_view`: the control that draws a `Comparison`.
- `src/main_window`: toolbar, edit panes, files, clipboard.
- `diffcore` (the first three) has no UI code, and `tests/` covers it.

## Constraints

- C++ headers are `.hpp`; `.h` is only for C headers. Include project headers relative to `src/` (no `../` or
  `src/` prefix), which CMake puts on the include path.
- Keep it lightweight: no third-party libraries or UI frameworks, and link the runtime statically.
- Never write to the user's files, and never use the network.
- Drawing must stay proportional to what is on screen, so files with 200,000 lines stay smooth.
- The manifest is embedded through `res/app.rc`, so the linker's own manifest is turned off.

## Not yet checked

- First build with MSVC (developed with GCC, tested under Wine).
- Drag and drop, the Open dialog, and moving between monitors with different scaling.
