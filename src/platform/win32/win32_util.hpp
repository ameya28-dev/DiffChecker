#ifndef DIFFCHECKER_PLATFORM_WIN32_WIN32_UTIL_HPP
#define DIFFCHECKER_PLATFORM_WIN32_WIN32_UTIL_HPP

#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>

#include "platform/win32/windows_api.hpp"

struct GlobalDeleter {
    void operator()(HGLOBAL h) const {
        GlobalFree(h);
    }
};

using UniqueGlobal = std::unique_ptr<void, GlobalDeleter>;

struct GdiDeleter {
    void operator()(HGDIOBJ h) const {
        DeleteObject(h);
    }
};

using UniqueFont   = std::unique_ptr<std::remove_pointer_t<HFONT>, GdiDeleter>;
using UniqueBitmap = std::unique_ptr<std::remove_pointer_t<HBITMAP>, GdiDeleter>;

// The core uses char16_t and Windows uses wchar_t. Both are UTF-16 here, so text can be passed without copying.
static_assert(sizeof(wchar_t) == sizeof(char16_t));

inline const wchar_t* asWide(const char16_t* s) {
    return reinterpret_cast<const wchar_t*>(s);
}

inline wchar_t* asWide(char16_t* s) {
    return reinterpret_cast<wchar_t*>(s);
}

inline const char16_t* asUtf16(const wchar_t* s) {
    return reinterpret_cast<const char16_t*>(s);
}

inline std::wstring toWide(std::u16string_view s) {
    return {s.begin(), s.end()};
}

inline std::u16string windowText(HWND hwnd) {
    std::u16string s(static_cast<size_t>(GetWindowTextLengthW(hwnd)), u'\0');
    if (!s.empty()) {
        s.resize(static_cast<size_t>(GetWindowTextW(hwnd, asWide(s.data()), static_cast<int>(s.size()) + 1)));
    }
    return s;
}

// Window procedure that forwards to T::handle(message, wParam, lParam).
// T needs a public `HWND hwnd_`. Pass `this` as the last CreateWindowEx argument.
template <class T>
LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* self  = static_cast<T*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<T*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, message, w, l);
    }
    try {
        return self->handle(message, w, l);
    } catch (const std::bad_alloc&) { // exceptions must not cross into Windows code
        MessageBoxW(hwnd, L"There is not enough memory for this.", L"Diff Checker", MB_ICONERROR);
        return 0;
    }
}

#endif // DIFFCHECKER_PLATFORM_WIN32_WIN32_UTIL_HPP
