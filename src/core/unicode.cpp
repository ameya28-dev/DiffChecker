#include "core/unicode.hpp"

#include <algorithm>
#include <iterator>

#include "core/unicode_tables.hpp"

namespace {

    // The last range that starts at or before c, or nullptr.
    template <class T, size_t N>
    const T* findRange(const T (&ranges)[N], char32_t c) {
        const T* after = std::upper_bound(std::begin(ranges), std::end(ranges), c,
            [](char32_t value, const T& range) { return value < range.first; });
        return after == std::begin(ranges) || c > after[-1].last ? nullptr : after - 1;
    }

    char32_t lowerCodePoint(const char32_t c) {
        const LowerRange* range = findRange(kLowerRanges, c);
        if (!range || (c - range->first) % static_cast<char32_t>(range->step) != 0) {
            return c;
        }
        return static_cast<char32_t>(static_cast<int>(c) + range->delta);
    }

} // namespace

bool isLetterOrDigit(const char16_t c) {
    if (c < 0x80) {
        return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
    }
    return findRange(kWordRanges, c) != nullptr;
}

void toLower(std::u16string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        const char16_t c = s[i];
        if (c < 0x80) {
            if (c >= u'A' && c <= u'Z') {
                s[i] = static_cast<char16_t>(c + 32);
            }
        } else if (isHighSurrogate(c) && i + 1 < s.size() && isLowSurrogate(s[i + 1])) {
            const char32_t lower = lowerCodePoint(0x10000 + ((c - 0xD800u) << 10) + (s[i + 1] - 0xDC00u));
            s[i]                 = static_cast<char16_t>(0xD800 + ((lower - 0x10000) >> 10));
            s[++i]               = static_cast<char16_t>(0xDC00 + (lower & 0x3FF));
        } else {
            s[i] = static_cast<char16_t>(lowerCodePoint(c));
        }
    }
}

void appendCodePoint(std::u16string& out, const char32_t c) {
    if (c < 0x10000) {
        out += static_cast<char16_t>(c);
    } else {
        out += static_cast<char16_t>(0xD800 + ((c - 0x10000) >> 10));
        out += static_cast<char16_t>(0xDC00 + (c & 0x3FF));
    }
}

std::u16string decimal(const int value) {
    const std::string s = std::to_string(value);
    return {s.begin(), s.end()};
}
