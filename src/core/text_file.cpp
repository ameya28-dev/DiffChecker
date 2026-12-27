#include "core/text_file.hpp"

#include <windows.h>

#include <memory>

namespace {

constexpr LONGLONG kMaxFileSize = 64ll * 1024 * 1024;

struct HandleCloser {
    void operator()(HANDLE h) const { CloseHandle(h); }
};

std::wstring convert(UINT codePage, DWORD flags, std::string_view bytes) {
    if (bytes.empty()) return {};
    const int size = static_cast<int>(bytes.size());
    const int length = MultiByteToWideChar(codePage, flags, bytes.data(), size, nullptr, 0);
    std::wstring out(static_cast<size_t>(length), L'\0');
    if (length > 0) MultiByteToWideChar(codePage, flags, bytes.data(), size, out.data(), length);
    return out;
}

std::wstring fromUtf16(std::string_view bytes, bool bigEndian) {
    std::wstring out(bytes.size() / 2, L'\0');
    for (size_t i = 0; i < out.size(); ++i) {
        const auto first = static_cast<unsigned char>(bytes[2 * i]);
        const auto second = static_cast<unsigned char>(bytes[2 * i + 1]);
        out[i] = static_cast<wchar_t>(bigEndian ? first << 8 | second : second << 8 | first);
    }
    return out;
}

const wchar_t *describeLineBreaks(std::wstring_view s) {
    bool crlf = false, lf = false, cr = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\n') {
            lf = true;
        } else if (s[i] == L'\r') {
            if (i + 1 < s.size() && s[i + 1] == L'\n') crlf = true, ++i;
            else cr = true;
        }
    }
    if (crlf + lf + cr > 1) return L"mixed line endings";
    return crlf ? L"CRLF" : lf ? L"LF" : cr ? L"CR" : L"one line";
}

} // namespace

std::wstring withCrlf(std::wstring_view s) {
    std::wstring out;
    out.reserve(s.size() + s.size() / 16);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\r' || s[i] == L'\n') {
            if (s[i] == L'\r' && i + 1 < s.size() && s[i + 1] == L'\n') ++i;
            out += L"\r\n";
        } else {
            out += s[i] == L'\0' ? L'\xFFFD' : s[i];
        }
    }
    return out;
}

LoadedText decodeText(std::string_view bytes) {
    std::wstring text;
    const wchar_t *encoding = L"UTF-8";
    if (bytes.starts_with("\xFF\xFE")) {
        encoding = L"UTF-16";
        text = fromUtf16(bytes.substr(2), false);
    } else if (bytes.starts_with("\xFE\xFF")) {
        encoding = L"UTF-16 BE";
        text = fromUtf16(bytes.substr(2), true);
    } else {
        if (bytes.starts_with("\xEF\xBB\xBF")) {
            encoding = L"UTF-8 BOM";
            bytes.remove_prefix(3);
        }
        text = convert(CP_UTF8, MB_ERR_INVALID_CHARS, bytes);
        if (text.empty() && !bytes.empty()) {
            encoding = L"ANSI";
            text = convert(CP_ACP, 0, bytes);
        }
    }
    return {withCrlf(text), std::wstring(encoding) + L", " + describeLineBreaks(text)};
}

std::optional<LoadedText> loadTextFile(const std::wstring &path, std::wstring &error) {
    const HANDLE raw = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, OPEN_EXISTING, 0, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        error = L"It may have been moved, or you may not have permission to read it.";
        return std::nullopt;
    }
    const std::unique_ptr<void, HandleCloser> file(raw);

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size)) {
        error = L"Its size could not be read.";
        return std::nullopt;
    }
    if (size.QuadPart > kMaxFileSize) {
        error = L"It is larger than 64 MB.";
        return std::nullopt;
    }
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    size_t done = 0;
    while (done < bytes.size()) {
        DWORD got = 0;
        if (!ReadFile(file.get(), bytes.data() + done, static_cast<DWORD>(bytes.size() - done), &got, nullptr)) {
            error = L"Reading it failed.";
            return std::nullopt;
        }
        if (got == 0) break;
        done += got;
    }
    bytes.resize(done);
    return decodeText(bytes);
}
