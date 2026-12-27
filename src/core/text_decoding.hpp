#ifndef DIFFCHECKER_CORE_TEXT_DECODING_HPP
#define DIFFCHECKER_CORE_TEXT_DECODING_HPP

#include <string>
#include <string_view>

struct LoadedText {
    std::u16string text;        // line breaks are always CRLF, as Windows edit controls expect
    std::u16string description; // such as "UTF-8, LF"
};

// Converts every line break to CRLF, and NUL characters to U+FFFD.
std::u16string withCrlf(std::u16string_view s);

// Decodes bytes in a legacy 8-bit or multi-byte encoding.
using LegacyDecoder = std::u16string (*)(std::string_view bytes);
std::u16string decodeWindows1252(std::string_view bytes);

// Detects the encoding: a byte order mark, then valid UTF-8, then whatever `legacy` decodes.
LoadedText decodeText(std::string_view bytes, LegacyDecoder legacy = decodeWindows1252);

#endif // DIFFCHECKER_CORE_TEXT_DECODING_HPP
