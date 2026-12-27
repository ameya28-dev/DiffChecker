#include "platform/win32/diff_view.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "platform/win32/win32_util.hpp"

namespace {

    COLORREF toColorRef(const Color color) {
        return RGB(color.red, color.green, color.blue);
    }

    // Draws with GDI. The font must already be selected into the device context.
    class GdiCanvas final : public Canvas {
    public:
        explicit GdiCanvas(const HDC dc) : dc_(dc) {
            SetBkMode(dc, TRANSPARENT);
        }

        void fill(const Rect& area, const Color color) override {
            const RECT r{area.left, area.top, area.right, area.bottom};
            SetBkColor(dc_, toColorRef(color));
            ExtTextOutW(dc_, 0, 0, ETO_OPAQUE, &r, nullptr, 0, nullptr);
        }

        void text(const int x, const int y, const std::u16string_view s, const Color color, const Rect& clip) override {
            const RECT r{clip.left, clip.top, clip.right, clip.bottom};
            SetTextColor(dc_, toColorRef(color));
            ExtTextOutW(dc_, x, y, ETO_CLIPPED, &r, asWide(s.data()), static_cast<UINT>(s.size()), nullptr);
        }

        void measure(const std::u16string_view s, std::vector<int>& extents) override {
            SIZE size;
            GetTextExtentExPointW(dc_, asWide(s.data()), static_cast<int>(s.size()), 0, nullptr, extents.data(), &size);
        }

    private:
        HDC dc_;
    };

    std::optional<Scroll> scrollForBar(const bool vertical, const int request) {
        switch (request) {
        case SB_LINEUP:
            return vertical ? Scroll::LineUp : Scroll::ColumnsLeft;
        case SB_LINEDOWN:
            return vertical ? Scroll::LineDown : Scroll::ColumnsRight;
        case SB_PAGEUP:
            return vertical ? Scroll::PageUp : Scroll::PageLeft;
        case SB_PAGEDOWN:
            return vertical ? Scroll::PageDown : Scroll::PageRight;
        case SB_TOP:
            return vertical ? Scroll::Top : Scroll::LineStart;
        case SB_BOTTOM:
            return vertical ? Scroll::Bottom : Scroll::LineEnd;
        default:
            return std::nullopt;
        }
    }

    std::optional<Scroll> scrollForKey(const WPARAM key, const bool control) {
        switch (key) {
        case VK_UP:
            return Scroll::LineUp;
        case VK_DOWN:
            return Scroll::LineDown;
        case VK_LEFT:
            return Scroll::ColumnsLeft;
        case VK_RIGHT:
            return Scroll::ColumnsRight;
        case VK_PRIOR:
            return Scroll::PageUp;
        case VK_NEXT:
        case VK_SPACE:
            return Scroll::PageDown;
        case VK_HOME:
            return control ? Scroll::Top : Scroll::LineStart;
        case VK_END:
            return control ? Scroll::Bottom : Scroll::LineEnd;
        default:
            return std::nullopt;
        }
    }

} // namespace

HWND DiffView::create(const HWND parent, const int id, const HINSTANCE instance) {
    WNDCLASSW wc{};
    wc.lpfnWndProc   = windowProc<DiffView>;
    wc.hInstance     = instance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"DiffView";
    RegisterClassW(&wc);
    return CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_CLIPSIBLINGS | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL,
        0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, this);
}

void DiffView::setComparison(Comparison comparison) {
    viewer_.setComparison(std::move(comparison));
    blockChanged();
}

void DiffView::setLanguages(const std::array<const Language*, 2>& languages) {
    viewer_.setLanguages(languages);
    refresh();
}

void DiffView::setTheme(const Theme& theme) {
    viewer_.setTheme(theme);
    refresh();
}

void DiffView::setInline(const bool on) {
    if (on == viewer_.isInline()) {
        return;
    }
    viewer_.setInline(on);
    blockChanged();
}

void DiffView::setFont(const HFONT font, const int dpi) {
    font_             = font;
    const HDC dc      = GetDC(hwnd_);
    const HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    viewer_.setFont(static_cast<int>(tm.tmAveCharWidth), static_cast<int>(tm.tmHeight), dpi);
    refresh();
}

void DiffView::goToBlock(const int index) {
    viewer_.goToBlock(index);
    blockChanged();
}

void DiffView::refresh() {
    SCROLLINFO si{};
    si.cbSize = sizeof si;
    si.fMask  = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMax   = std::max(0, viewer_.totalRows() - 1);
    si.nPage  = static_cast<UINT>(viewer_.visibleRows());
    si.nPos   = viewer_.top();
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
    si.nMax  = viewer_.totalColumns() - 1;
    si.nPage = static_cast<UINT>(viewer_.visibleColumns());
    si.nPos  = viewer_.column();
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void DiffView::blockChanged() {
    refresh();
    if (onBlockChanged) {
        onBlockChanged();
    }
}

void DiffView::scroll(const Scroll request) {
    viewer_.scroll(request);
    refresh();
}

void DiffView::onScrollBar(const bool vertical, const int request) {
    if (request == SB_THUMBTRACK || request == SB_THUMBPOSITION) {
        SCROLLINFO si{};
        si.cbSize = sizeof si;
        si.fMask  = SIF_TRACKPOS;
        GetScrollInfo(hwnd_, vertical ? SB_VERT : SB_HORZ, &si);
        viewer_.scrollTo(vertical ? si.nTrackPos : viewer_.top(), vertical ? viewer_.column() : si.nTrackPos);
        refresh();
    } else if (const auto action = scrollForBar(vertical, request)) {
        scroll(*action);
    }
}

void DiffView::onWheel(const UINT message, const WPARAM w) {
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    if (lines == WHEEL_PAGESCROLL) {
        lines = static_cast<UINT>(viewer_.visibleRows());
    }
    wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(w) * static_cast<int>(lines);
    const int steps = wheelRemainder_ / WHEEL_DELTA;
    wheelRemainder_ -= steps * WHEEL_DELTA;
    if (message == WM_MOUSEHWHEEL) {
        viewer_.scrollBy(0, steps * 2);
    } else if (GET_KEYSTATE_WPARAM(w) & MK_SHIFT) {
        viewer_.scrollBy(0, -steps * 2);
    } else {
        viewer_.scrollBy(-steps, 0);
    }
    refresh();
}

void DiffView::onKey(const WPARAM key) {
    if (const auto action = scrollForKey(key, GetKeyState(VK_CONTROL) < 0)) {
        scroll(*action);
    }
}

LRESULT DiffView::handle(const UINT message, const WPARAM w, const LPARAM l) {
    switch (message) {
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SIZE:
        viewer_.setSize(LOWORD(l), HIWORD(l));
        refresh();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        onPaint();
        return 0;
    case WM_VSCROLL:
    case WM_HSCROLL:
        onScrollBar(message == WM_VSCROLL, LOWORD(w));
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        onWheel(message, w);
        return 0;
    case WM_KEYDOWN:
        onKey(w);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd_);
        if (viewer_.isInStrip(GET_X_LPARAM(l))) {
            SetCapture(hwnd_);
            viewer_.dragStrip(GET_Y_LPARAM(l));
            refresh();
        }
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == hwnd_) {
            viewer_.dragStrip(GET_Y_LPARAM(l));
            refresh();
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd_) {
            ReleaseCapture();
        }
        return 0;
    default:
        return DefWindowProcW(hwnd_, message, w, l);
    }
}

void DiffView::onPaint() {
    PAINTSTRUCT ps;
    const HDC screen = BeginPaint(hwnd_, &ps);
    RECT client;
    GetClientRect(hwnd_, &client);
    const HDC dc = CreateCompatibleDC(screen);
    const UniqueBitmap bitmap(CreateCompatibleBitmap(
        screen, std::max(1, static_cast<int>(client.right)), std::max(1, static_cast<int>(client.bottom))));
    const HGDIOBJ oldBitmap = SelectObject(dc, bitmap.get());
    const HGDIOBJ oldFont   = SelectObject(dc, font_);
    GdiCanvas canvas(dc);
    viewer_.paint(canvas);
    BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteDC(dc);
    EndPaint(hwnd_, &ps);
}
