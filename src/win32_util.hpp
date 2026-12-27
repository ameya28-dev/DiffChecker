#pragma once
#include <windows.h>

#include <memory>
#include <new>
#include <string>
#include <type_traits>

struct GdiDeleter {
    void operator()(HGDIOBJ h) const { DeleteObject(h); }
};
using UniqueFont = std::unique_ptr<std::remove_pointer_t<HFONT>, GdiDeleter>;
using UniqueBitmap = std::unique_ptr<std::remove_pointer_t<HBITMAP>, GdiDeleter>;

inline std::wstring windowText(HWND hwnd) {
    std::wstring s(static_cast<size_t>(GetWindowTextLengthW(hwnd)), L'\0');
    if (!s.empty()) s.resize(static_cast<size_t>(GetWindowTextW(hwnd, s.data(), static_cast<int>(s.size()) + 1)));
    return s;
}

// Window procedure that forwards to T::handle(message, wParam, lParam).
// T needs a public `HWND hwnd_`. Pass `this` as the last CreateWindowEx argument.
template <class T> LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto *self = static_cast<T *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto *self = reinterpret_cast<T *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, message, w, l);
    try {
        return self->handle(message, w, l);
    } catch (const std::bad_alloc &) { // exceptions must not cross into Windows code
        MessageBoxW(hwnd, L"There is not enough memory for this.", L"Diff Checker", MB_ICONERROR);
        return 0;
    }
}
