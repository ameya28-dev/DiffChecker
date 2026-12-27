#include "core/text_decoding.hpp"

#include <optional>
#include <utility>

#include "core/unicode.hpp"

namespace {

    // Returns nothing if any byte is not valid UTF-8.
    std::optional<std::u16string> fromUtf8(const std::string_view bytes) {
        std::u16string out;
        out.reserve(bytes.size());
        for (size_t i = 0; i < bytes.size();) {
            const auto first = static_cast<unsigned char>(bytes[i++]);
            if (first < 0x80) {
                out += static_cast<char16_t>(first);
                continue;
            }
            const int extra = first >= 0xC2 && first < 0xE0 ? 1
                            : (first & 0xF0) == 0xE0        ? 2
                            : first >= 0xF0 && first < 0xF5 ? 3
                                                            : 0;
            if (extra == 0 || bytes.size() - i < static_cast<size_t>(extra)) {
                return std::nullopt;
            }
            char32_t c = first & (0x3Fu >> extra);
            for (int k = 0; k < extra; ++k) {
                const auto next = static_cast<unsigned char>(bytes[i++]);
                if ((next & 0xC0) != 0x80) {
                    return std::nullopt;
                }
                c = c << 6 | (next & 0x3Fu);
            }
            const bool overlong = (extra == 2 && c < 0x800) || (extra == 3 && c < 0x10000);
            if (overlong || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF) {
                return std::nullopt;
            }
            appendCodePoint(out, c);
        }
        return out;
    }

    std::u16string fromUtf16(const std::string_view bytes, const bool bigEndian) {
        std::u16string out(bytes.size() / 2, u'\0');
        for (size_t i = 0; i < out.size(); ++i) {
            const auto first  = static_cast<unsigned char>(bytes[2 * i]);
            const auto second = static_cast<unsigned char>(bytes[2 * i + 1]);
            out[i]            = static_cast<char16_t>(bigEndian ? first << 8 | second : second << 8 | first);
        }
        return out;
    }

    const char16_t* describeLineBreaks(const std::u16string_view s) {
        bool crlf = false, lf = false, cr = false;
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == u'\n') {
                lf = true;
            } else if (s[i] == u'\r') {
                if (i + 1 < s.size() && s[i + 1] == u'\n') {
                    crlf = true, ++i;
                } else {
                    cr = true;
                }
            }
        }
        if (crlf + lf + cr > 1) {
            return u"mixed line endings";
        }
        return crlf ? u"CRLF" : lf ? u"LF" : cr ? u"CR" : u"one line";
    }

} // namespace

std::u16string withCrlf(const std::u16string_view s) {
    std::u16string out;
    out.reserve(s.size() + s.size() / 16);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == u'\r' || s[i] == u'\n') {
            if (s[i] == u'\r' && i + 1 < s.size() && s[i + 1] == u'\n') {
                ++i;
            }
            out += u"\r\n";
        } else {
            out += s[i] == u'\0' ? u'\xFFFD' : s[i];
        }
    }
    return out;
}

std::u16string decodeWindows1252(std::string_view bytes) {
    // 0x80 to 0x9F; the rest of the encoding matches Unicode.
    static constexpr char16_t kSpecial[] = {0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6,
        0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013,
        0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};
    std::u16string out;
    out.reserve(bytes.size());
    for (const char byte : bytes) {
        const auto c = static_cast<unsigned char>(byte);
        out += c >= 0x80 && c < 0xA0 ? kSpecial[c - 0x80] : static_cast<char16_t>(c);
    }
    return out;
}

LoadedText decodeText(std::string_view bytes, const LegacyDecoder legacy) {
    std::u16string text;
    const char16_t* encoding = u"UTF-8";
    if (bytes.starts_with("\xFF\xFE")) {
        encoding = u"UTF-16";
        text     = fromUtf16(bytes.substr(2), false);
    } else if (bytes.starts_with("\xFE\xFF")) {
        encoding = u"UTF-16 BE";
        text     = fromUtf16(bytes.substr(2), true);
    } else {
        if (bytes.starts_with("\xEF\xBB\xBF")) {
            encoding = u"UTF-8 BOM";
            bytes.remove_prefix(3);
        }
        if (auto decoded = fromUtf8(bytes)) {
            text = std::move(*decoded);
        } else {
            encoding = u"ANSI";
            text     = legacy(bytes);
        }
    }
    return {withCrlf(text), std::u16string(encoding) + u", " + describeLineBreaks(text)};
}
