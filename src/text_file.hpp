#pragma once
#include <optional>
#include <string>
#include <string_view>

struct LoadedText {
    std::wstring text;        // line breaks are always CRLF, as edit controls expect
    std::wstring description; // such as "UTF-8, LF"
};

// Converts every line break to CRLF, and NUL characters to U+FFFD.
std::wstring withCrlf(std::wstring_view s);

// Detects the encoding: a byte order mark, then valid UTF-8, then the system code page.
LoadedText decodeText(std::string_view bytes);

// Reads a whole file. On failure returns nothing and sets `error` to a readable reason.
std::optional<LoadedText> loadTextFile(const std::wstring &path, std::wstring &error);
