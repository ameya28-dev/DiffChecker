# Diff Checker

Lightweight, offline diff tool. C++20 and CMake, with shared code for everything but the windows, and a native UI
per platform. Windows (plain Win32 API, MSVC) and Linux (GTK 4) work today. macOS (AppKit) is planned; there, only the
shared code and its tests build so far.

## Commands

- Configure: `cmake --preset x64`
- Build: `cmake --build --preset x64-debug` (or `x64-release`)
- Test: `ctest --preset x64-debug`
- Linux or macOS: use the `unix-debug` or `unix-release` preset for all three steps
- Static analysis: `cmake --build --preset x64-debug --target cppcheck` (needs cppcheck; any finding fails it)
- More static analysis: the same with `--target clang-tidy --parallel` (needs clang-tidy 22 or later);
  `clang-tidy-<file name>`, such as `clang-tidy-main_window`, checks one file
- Format: `clang-format -i` on the `.cpp` and `.hpp` files
- Run: `out/build/x64/Debug/DiffChecker.exe [left-file [right-file]]`

`cl` does not need to be on PATH; CMake's Visual Studio generator finds it. If `cmake` is missing or too
old for the installed Visual Studio, use the bundled one under
`<VS install>/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/`.

## Layout

- `src/core/diff_engine`: Myers diff on integer ids. No Windows or text knowledge.
- `src/core/comparison`: lines, options, row pairing, word highlights, unified diff output.
- `src/core/text_decoding`: detecting encodings and line endings.
- `src/core/languages`: every language that can be coloured: its files, its Lexilla lexer, keywords and styles.
- `src/core/highlighter`: runs a lexer over a text, from the top and only as far as needed.
- `src/core/unicode`: letters and lowercase. Its tables come from `tools/generate_unicode_tables.py`.
- `src/app/diff_viewer`: shows a `Comparison`: scrolling, moving between differences, colours, what each row draws.
- `src/app/canvas`: the three drawing operations a platform provides for it.
- `src/app/documents`: which file is on each side, its language, and the wording of labels and status text.
- `src/app/editor_colors`: what to colour in the two texts while they are being edited.
- `src/app/theme`: the light and dark colours. A test checks that text is readable on every background.
- `src/platform/win32/diff_view`: the control around a `DiffViewer`: input, scroll bars, and a GDI `Canvas`.
- `src/platform/win32/main_window`: toolbar, edit panes, files, clipboard.
- `src/platform/win32/text_editor`: an edit pane: a rich edit control kept to plain text, with its keys and menu.
  Insert text only with its `insertText`; the control's own messages can read text as RTF.
- `src/platform/win32/dark_mode`: making Windows draw its controls dark. `settings`: the saved font and theme.
- `src/platform/win32/file_reader`: reading files, and text in the system code page.
- `src/platform/linux/diff_view`: the same control in GTK 4. Its `Canvas` draws through GTK's snapshots.
- `src/platform/linux/main_window`: the GTK window. `application` starts it; `gtk_util` owns GTK objects.
- `src/platform/linux/appearance`: the font and theme: saving them, and applying them through CSS and GTK's settings.
- `src/platform/linux/text_editor`: an edit pane. `choice_button`: the language list, which must not grab the
  input, because WSLg closes lists that do.
- `src/platform/unix/file_reader`: reading files on Linux, and later on macOS.
- `src/platform/win32/windows_api`: the Windows headers, in the order they need. Include it, not `<windows.h>`.
- `third_party/lexilla`: the Lexilla library, unmodified. Its README says how to add a lexer or update it.
- `.github/workflows/release.yml`: builds, tests and publishes a version when its tag is pushed.
- `main.cpp`: the entry point for every platform. It stays in the project root.
- `diffcore` is everything in `src/core` and `diffapp` everything in `src/app`. Each has its tests in `tests/`.

## Constraints

- `src/core` and `src/app` make no operating system calls. Behaviour that every platform needs goes there, not
  in a UI. Their text is UTF-16 (`char16_t`) on every platform.
- Code must be clang-formatted and have no cppcheck findings. Fix findings; suppress one only if it is wrong, with
  an inline comment saying why. `diffchecker.cppcheck` holds the paths and suppressions, `CMakeLists.txt` the flags.
- Before finishing a change, run the `cppcheck` and `clang-tidy` targets and add no new findings. `.clang-tidy` turns
  only `bugprone-*` and `cert-*` into errors, so read the output even when it passes.
- Mark by-value parameters `const` in function definitions when they never change, but not in declarations.
- Stick to standard C++: no compiler extensions, and include guards (`DIFFCHECKER_<PATH>_HPP`) instead of
  `#pragma once`. Windows types and calling conventions stay in `src/platform/win32` and `main.cpp`.
- C++ headers are `.hpp`; `.h` is only for C headers. Include project headers relative to `src/` (no `../` or
  `src/` prefix), which CMake puts on the include path.
- Keep it lightweight. A third-party library is fine where it does a job better than our own code would. Put its source
  in `third_party/`, unmodified and with its licence, so that builds work offline. Do not format or analyse it.
- Use no UI frameworks, and link the runtime statically on Windows. Linux uses the system's GTK 4, which CMake finds
  with pkg-config. Without it, only the shared code is built.
- Core text uses CRLF on Windows, as its edit controls need, and LF on Linux. GTK takes UTF-8, so convert only what is
  drawn.
- cppcheck and clang-tidy check only the UI of the platform they run on, so run them on both after changing shared code.
- Never write to the user's files, and never use the network. The app saves only its own font and theme.
- Drawing must stay proportional to what is on screen, so files with 200,000 lines stay smooth.
- The manifest is embedded through `res/app.rc`, so the linker's own manifest is turned off.

## Not yet checked

- Building the shared code on macOS, or with libc++.
- Windows: drag and drop, the Open dialog, and moving between monitors with different scaling.
- Linux: dragging a file from a real file manager, touchpad scrolling, screen readers, and fractional scaling.
