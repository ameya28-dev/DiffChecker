# Diff Checker

A small, offline text comparison tool, written in C++20. It uses each system's own controls: the plain Win32 API on
Windows 10 and 11, and GTK 4 on Linux. It only reads your files, never changes them, and never uses the network.

## Download

The [releases page](https://github.com/ameya28-dev/DiffChecker/releases) has builds for 64-bit Windows and Linux. The
Linux build needs GTK 4.14 and glibc 2.39 or later, as in Ubuntu 24.04. Windows may warn about the app, because it is
not signed.

## Build

### Windows

You need Visual Studio with the "Desktop development with C++" workload, and CMake 3.21 or later.
Visual Studio 2026 (version 18) needs CMake 4.2 or later; the copy bundled with it is new enough.

    cmake --preset x64
    cmake --build --preset x64-release
    ctest --preset x64-release

The app is then at `out/build/x64/Release/DiffChecker.exe`. MSVC does not need to be on PATH.

If `cmake` is not found, run the commands from "x64 Native Tools Command Prompt for VS", or open the
folder in Visual Studio or CLion.

### Linux

You need GCC or Clang, CMake 3.21 or later, and GTK 4.10 or later from your distribution:

| Distribution | Command |
| --- | --- |
| Arch | `sudo pacman -Syu gtk4 pkgconf` |
| Debian, Ubuntu | `sudo apt install libgtk-4-dev pkg-config` |
| Fedora | `sudo dnf install gtk4-devel pkgconf` |

    cmake --preset unix-release
    cmake --build --preset unix-release
    ctest --preset unix-release

Without GTK, only the comparison code and its tests are built.

### macOS

There is no app yet. The Linux commands build the comparison code and its tests.

## Release

Set the version in `CMakeLists.txt`, commit it, and push a matching tag. GitHub then builds, tests and publishes it for
Windows and Linux.

    git tag v1.0.0
    git push origin v1.0.0

To try the build without publishing, run the "Release" workflow by hand from the repository's Actions tab.

## Use

    DiffChecker [left-file [right-file]]

Diff Checker colours code, also while you edit it, in over 30 languages, including C, C++, Python, JavaScript,
TypeScript, Bash, Markdown, JSON, YAML and TOML. The language comes from the file's name, or from the text when that is
clear. To choose it yourself, use the list in the bottom right corner.

You can also choose the font, its size and weight ("Font..." on Windows, "Aa" on Linux), and a light or dark theme. By
default the app follows the system's theme. It remembers these choices in the registry under `HKCU\Software\DiffChecker`
on Windows, and in `~/.config/diffchecker/settings.ini` on Linux.

| Key | Action |
| --- | --- |
| F5 | Compare |
| Esc | Back to editing |
| F7 / F8 | Previous / next difference |
| Ctrl+Tab | Move from an edit pane to the next control (Tab types a tab) |
| Ctrl+1 / Ctrl+2 | Open the left / right file |

## Licences

The colouring uses [Lexilla](https://www.scintilla.org/Lexilla.html), whose source is in `third_party/lexilla`. Its
licence is in [License.txt](third_party/lexilla/License.txt).
