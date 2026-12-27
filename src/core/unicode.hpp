#ifndef DIFFCHECKER_CORE_UNICODE_HPP
#define DIFFCHECKER_CORE_UNICODE_HPP

#include <string>
#include <string_view>

// Text is UTF-16 on every platform. These give the same answers everywhere, whatever the system locale.

inline bool isHighSurrogate(char16_t c) {
    return c >= 0xD800 && c < 0xDC00;
}

inline bool isLowSurrogate(char16_t c) {
    return c >= 0xDC00 && c < 0xE000;
}

bool isLetterOrDigit(char16_t c);

// Lowercases in place. The length never changes, so positions stay valid.
void toLower(std::u16string& s);

void appendCodePoint(std::u16string& out, char32_t c);

std::u16string decimal(int value);

#endif // DIFFCHECKER_CORE_UNICODE_HPP
