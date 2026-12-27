#ifndef DIFFCHECKER_CORE_TEXT_DECODING_HPP
#define DIFFCHECKER_CORE_TEXT_DECODING_HPP

#include <optional>
#include <string>
#include <string_view>

struct LoadedText {
    std::u16string text; // every line break is the one that was asked for
    std::u16string description; // such as "UTF-8, LF"
};

enum class LineBreak { Lf, CrLf };

// Converts every line break to one kind, and NUL characters to U+FFFD.
std::u16string withLineBreaks(std::u16string_view s, LineBreak lineBreak);

// Returns nothing if any byte is not valid UTF-8.
std::optional<std::u16string> fromUtf8(std::string_view bytes);

// Half of a surrogate pair becomes U+FFFD.
std::string toUtf8(std::u16string_view s);

// Decodes bytes in a legacy 8-bit or multi-byte encoding.
using LegacyDecoder = std::u16string (*)(std::string_view bytes);
std::u16string decodeWindows1252(std::string_view bytes);

// Detects the encoding: a byte order mark, then valid UTF-8, then whatever `legacy` decodes.
LoadedText decodeText(std::string_view bytes, LineBreak lineBreak, LegacyDecoder legacy = decodeWindows1252);

#endif // DIFFCHECKER_CORE_TEXT_DECODING_HPP
