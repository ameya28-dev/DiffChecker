# Lexilla

The syntax highlighting library from the Scintilla project, https://www.scintilla.org. Version 5.6.0, unmodified.
`License.txt` is its licence.

Only the parts that Diff Checker uses are here:

- `lexlib/`, and the files of `lexers/` for the languages in `src/core/languages.cpp`, come from `lexilla560.tgz`.
- `include/SciLexer.h` comes from there too. The other headers in `include/` come from `scintilla570.tgz`.
- `src/Lexilla.cxx` is left out because it needs every lexer. `src/core/languages.cpp` names the lexers directly.

To add a language, copy its lexer here from the same release, then describe it in `src/core/languages.cpp`.
To update, replace the files with those of a newer release.
