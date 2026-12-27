#ifndef DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP
#define DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP

#include <array>
#include <functional>

#include "app/diff_viewer.hpp"
#include "platform/win32/windows_api.hpp"

// Child window around a DiffViewer: input, scroll bars, and painting.
class DiffView {
public:
    HWND create(HWND parent, int id, HINSTANCE instance);

    HWND hwnd() const {
        return hwnd_;
    }

    const DiffViewer& viewer() const {
        return viewer_;
    }

    void setComparison(Comparison comparison);
    void setLanguages(const std::array<const Language*, 2>& languages);
    void setTheme(const Theme& theme);
    void setInline(bool on);
    void setFont(HFONT font, int dpi);
    void goToBlock(int index);

    std::function<void()> onBlockChanged;

    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    HWND hwnd_ = nullptr;

private:
    void refresh(); // after anything in the viewer changes
    void blockChanged();
    void scroll(Scroll request);
    void onScrollBar(bool vertical, int request);
    void onWheel(UINT message, WPARAM w);
    void onKey(WPARAM key);
    void onPaint();

    DiffViewer viewer_;
    HFONT font_         = nullptr; // owned by the main window
    int wheelRemainder_ = 0;
};

#endif // DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP
