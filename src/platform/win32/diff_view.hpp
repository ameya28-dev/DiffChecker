#ifndef DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP
#define DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP

#include <functional>
#include <vector>

#include "core/comparison.hpp"
#include "platform/win32/windows_api.hpp"

// Child window that draws a Comparison, side by side or inline.
class DiffView {
public:
    HWND create(HWND parent, int id, HINSTANCE instance);

    HWND hwnd() const {
        return hwnd_;
    }

    void setComparison(Comparison comparison); // also jumps to the first difference

    const Comparison& comparison() const {
        return comparison_;
    }

    void setInline(bool on);
    void setFont(HFONT font, int dpi);

    // -1 when there are no differences.
    int currentBlock() const {
        return current_;
    }

    void goToBlock(int index); // wraps around at both ends

    std::function<void()> onBlockChanged;

    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    HWND hwnd_ = nullptr;

private:
    int scale(int value) const {
        return MulDiv(value, dpi_, 96);
    }

    int totalRows() const;

    Range blockRange(const Block& block) const {
        return inline_ ? block.inlineRows : block.rows;
    }

    int digits() const;

    int gutterWidth() const {
        return (digits() + 3) * charWidth_;
    }

    int stripWidth() const {
        return scale(14);
    }

    int visibleRows() const;
    int visibleColumns() const;

    void scrollTo(int top, int column);
    void updateScrollBars();
    void onScroll(bool vertical, int request);
    void onWheel(UINT message, WPARAM w);
    void onKey(WPARAM key);
    void onStripDrag(int y);

    void onPaint();
    void paint(HDC dc, const RECT& client);
    void paintSideBySideRow(HDC dc, int index, int y, int width);
    void paintInlineRow(HDC dc, int index, int y, int width);
    void paintStrip(HDC dc, const RECT& client);
    void drawNumber(HDC dc, int x, int y, int line);
    void drawText(
        HDC dc, int x, int y, int right, std::u16string_view s, const std::vector<Range>& marks, COLORREF markColor);

    Comparison comparison_;
    HFONT font_  = nullptr; // owned by the main window
    bool inline_ = false;
    int dpi_ = 96, charWidth_ = 8, rowHeight_ = 16;
    int top_ = 0, column_ = 0, current_ = -1, wheelRemainder_ = 0;
    // Scratch buffers reused for every line drawn.
    std::wstring chars_;
    std::vector<int> sources_, extents_;
};

#endif // DIFFCHECKER_PLATFORM_WIN32_DIFF_VIEW_HPP
