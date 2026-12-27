#include "platform/win32/diff_view.hpp"

#include <algorithm>

#include "platform/win32/win32_util.hpp"

namespace {

    constexpr COLORREF kBackground = RGB(255, 255, 255), kText = RGB(31, 35, 40), kNumber = RGB(89, 99, 110);
    constexpr COLORREF kGutter = RGB(246, 248, 250), kEmpty = RGB(240, 242, 245), kDivider = RGB(208, 215, 222);
    constexpr COLORREF kRemoved = RGB(255, 235, 233), kRemovedWord = RGB(255, 184, 176),
                       kRemovedSign = RGB(180, 30, 30);
    constexpr COLORREF kAdded = RGB(230, 255, 236), kAddedWord = RGB(151, 232, 170), kAddedSign = RGB(20, 110, 45);
    constexpr COLORREF kCurrent = RGB(9, 105, 218), kStripWindow = RGB(214, 220, 228);
    constexpr COLORREF kStripRemoved = RGB(224, 82, 82), kStripAdded = RGB(46, 160, 67);

    void fill(const HDC dc, const int left, const int top, const int right, const int bottom, const COLORREF color) {
        const RECT r{left, top, right, bottom};
        SetBkColor(dc, color);
        ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, nullptr, 0, nullptr);
    }

    void drawSign(const HDC dc, const int x, const int y, const bool added) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, added ? kAddedSign : kRemovedSign);
        TextOutW(dc, x, y, added ? L"+" : L"\x2212", 1);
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
    comparison_ = std::move(comparison);
    current_    = -1;
    scrollTo(0, 0);
    goToBlock(0);
}

void DiffView::setInline(const bool on) {
    if (on == inline_) {
        return;
    }
    inline_ = on;
    top_    = 0;
    scrollTo(0, column_);
    goToBlock(std::max(0, current_));
}

void DiffView::setFont(const HFONT font, const int dpi) {
    font_             = font;
    dpi_              = dpi;
    const HDC dc      = GetDC(hwnd_);
    const HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    charWidth_ = std::max(1, static_cast<int>(tm.tmAveCharWidth));
    rowHeight_ = static_cast<int>(tm.tmHeight) + scale(3);
    scrollTo(top_, column_);
}

void DiffView::goToBlock(const int index) {
    const int count = static_cast<int>(comparison_.blocks().size());
    if (count > 0) {
        current_       = index < 0 ? count - 1 : index >= count ? 0 : index;
        const Range r  = blockRange(comparison_.blocks()[static_cast<size_t>(current_)]);
        const int page = visibleRows(), height = r.end - r.begin;
        int top = top_;
        if (r.begin < top_ || r.end > top_ + page) {
            top = height >= page - 2 ? r.begin - 1 : r.begin - (page - height) / 3;
        }
        scrollTo(top, column_);
    }
    if (onBlockChanged) {
        onBlockChanged();
    }
}

int DiffView::totalRows() const {
    return static_cast<int>(inline_ ? comparison_.inlineRows().size() : comparison_.rows().size());
}

int DiffView::digits() const {
    int n = std::max(comparison_.text(Left).count(), comparison_.text(Right).count()), d = 1;
    while (n > 9) {
        n /= 10, ++d;
    }
    return std::max(d, 3);
}

int DiffView::visibleRows() const {
    RECT r;
    GetClientRect(hwnd_, &r);
    return std::max(1, static_cast<int>(r.bottom) / rowHeight_);
}

int DiffView::visibleColumns() const {
    RECT r;
    GetClientRect(hwnd_, &r);
    const int width = static_cast<int>(r.right) - stripWidth();
    const int text  = inline_ ? width - gutterWidth() - (digits() + 1) * charWidth_ : width / 2 - gutterWidth();
    return std::max(1, text / charWidth_);
}

void DiffView::scrollTo(const int top, const int column) {
    top_    = std::max(0, std::min(top, totalRows() - visibleRows()));
    column_ = std::max(0, std::min(column, comparison_.maxColumns() + 2 - visibleColumns()));
    updateScrollBars();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void DiffView::updateScrollBars() {
    SCROLLINFO si{};
    si.cbSize = sizeof si;
    si.fMask  = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMax   = std::max(0, totalRows() - 1);
    si.nPage  = static_cast<UINT>(visibleRows());
    si.nPos   = top_;
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
    si.nMax  = comparison_.maxColumns() + 1;
    si.nPage = static_cast<UINT>(visibleColumns());
    si.nPos  = column_;
    SetScrollInfo(hwnd_, SB_HORZ, &si, TRUE);
}

void DiffView::onScroll(const bool vertical, const int request) {
    SCROLLINFO si{};
    si.cbSize = sizeof si;
    si.fMask  = SIF_ALL;
    GetScrollInfo(hwnd_, vertical ? SB_VERT : SB_HORZ, &si);
    const int line = vertical ? 1 : 4, page = vertical ? visibleRows() : visibleColumns();
    int position = vertical ? top_ : column_;
    switch (request) {
    case SB_LINEUP:
        position -= line;
        break;
    case SB_LINEDOWN:
        position += line;
        break;
    case SB_PAGEUP:
        position -= page;
        break;
    case SB_PAGEDOWN:
        position += page;
        break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        position = si.nTrackPos;
        break;
    case SB_TOP:
        position = 0;
        break;
    case SB_BOTTOM:
        position = si.nMax;
        break;
    default:
        return;
    }
    if (vertical) {
        scrollTo(position, column_);
    } else {
        scrollTo(top_, position);
    }
}

void DiffView::onWheel(const UINT message, WPARAM w) {
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    if (lines == WHEEL_PAGESCROLL) {
        lines = static_cast<UINT>(visibleRows());
    }
    wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(w) * static_cast<int>(lines);
    const int steps = wheelRemainder_ / WHEEL_DELTA;
    wheelRemainder_ -= steps * WHEEL_DELTA;
    if (message == WM_MOUSEHWHEEL) {
        scrollTo(top_, column_ + steps * 2);
    } else if (GET_KEYSTATE_WPARAM(w) & MK_SHIFT) {
        scrollTo(top_, column_ - steps * 2);
    } else {
        scrollTo(top_ - steps, column_);
    }
}

void DiffView::onKey(const WPARAM key) {
    const bool control = GetKeyState(VK_CONTROL) < 0;
    switch (key) {
    case VK_UP:
        scrollTo(top_ - 1, column_);
        break;
    case VK_DOWN:
        scrollTo(top_ + 1, column_);
        break;
    case VK_LEFT:
        scrollTo(top_, column_ - 4);
        break;
    case VK_RIGHT:
        scrollTo(top_, column_ + 4);
        break;
    case VK_PRIOR:
        scrollTo(top_ - visibleRows(), column_);
        break;
    case VK_NEXT:
    case VK_SPACE:
        scrollTo(top_ + visibleRows(), column_);
        break;
    case VK_HOME:
        scrollTo(control ? 0 : top_, 0);
        break;
    case VK_END:
        if (control) {
            scrollTo(totalRows(), column_);
        } else {
            scrollTo(top_, comparison_.maxColumns());
        }
        break;
    default:
        break;
    }
}

void DiffView::onStripDrag(const int y) {
    if (totalRows() == 0) {
        return;
    }
    RECT r;
    GetClientRect(hwnd_, &r);
    const int height = std::max(1, std::min(static_cast<int>(r.bottom), totalRows() * rowHeight_));
    scrollTo(MulDiv(std::max(0, y), totalRows(), height) - visibleRows() / 2, column_);
}

LRESULT DiffView::handle(const UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SIZE:
        scrollTo(top_, column_);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        onPaint();
        return 0;
    case WM_VSCROLL:
    case WM_HSCROLL:
        onScroll(message == WM_VSCROLL, LOWORD(w));
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        onWheel(message, w);
        return 0;
    case WM_KEYDOWN:
        onKey(w);
        return 0;
    case WM_LBUTTONDOWN:
        {
            SetFocus(hwnd_);
            RECT r;
            GetClientRect(hwnd_, &r);
            if (GET_X_LPARAM(l) >= r.right - stripWidth()) {
                SetCapture(hwnd_);
                onStripDrag(GET_Y_LPARAM(l));
            }
            return 0;
        }
    case WM_MOUSEMOVE:
        if (GetCapture() == hwnd_) {
            onStripDrag(GET_Y_LPARAM(l));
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
    paint(dc, client);
    BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteDC(dc);
    EndPaint(hwnd_, &ps);
}

void DiffView::paint(const HDC dc, const RECT& client) {
    const int width = client.right - stripWidth();
    fill(dc, 0, 0, client.right, client.bottom, kBackground);
    Range current{-1, -1};
    if (current_ >= 0) {
        current = blockRange(comparison_.blocks()[static_cast<size_t>(current_)]);
    }

    for (int i = top_, y = 0; y < client.bottom && i < totalRows(); ++i, y += rowHeight_) {
        if (inline_) {
            paintInlineRow(dc, i, y, width);
        } else {
            paintSideBySideRow(dc, i, y, width);
        }
        if (i >= current.begin && i < current.end) {
            fill(dc, 0, y, scale(3), y + rowHeight_, kCurrent);
        }
    }
    if (!inline_) {
        fill(dc, width / 2 - 1, 0, width / 2, client.bottom, kDivider);
    }
    paintStrip(dc, client);
}

void DiffView::paintSideBySideRow(const HDC dc, const int index, const int y, const int width) {
    const Row& row                      = comparison_.rows()[static_cast<size_t>(index)];
    const Comparison::Highlights& marks = comparison_.highlights(index);
    const int bottom = y + rowHeight_, gutter = gutterWidth();
    for (const Side side : {Left, Right}) {
        const bool added = side == Right;
        const int x = added ? width / 2 : 0, right = added ? width : width / 2 - 1;
        const int line = added ? row.right : row.left;
        if (line < 0) {
            fill(dc, x, y, right, bottom, kEmpty);
            continue;
        }
        if (row.changed) {
            fill(dc, x, y, right, bottom, added ? kAdded : kRemoved);
            drawSign(dc, x + gutter - charWidth_ * 3 / 2, y, added);
        } else {
            fill(dc, x, y, x + gutter - charWidth_ / 2, bottom, kGutter);
        }
        drawNumber(dc, x + charWidth_ / 2 + scale(1), y, line);
        drawText(dc, x + gutter, y, right, comparison_.text(side).line(line), marks[side],
            added ? kAddedWord : kRemovedWord);
    }
}

void DiffView::paintInlineRow(const HDC dc, const int index, const int y, const int width) {
    const InlineRow& row                = comparison_.inlineRows()[static_cast<size_t>(index)];
    const Comparison::Highlights& marks = comparison_.highlights(row.row);
    const bool added                    = row.kind == InlineKind::Added;
    const Side side                     = added ? Right : Left;
    const int bottom = y + rowHeight_, numberWidth = (digits() + 1) * charWidth_;
    const int textLeft = gutterWidth() + numberWidth, numberLeft = charWidth_ / 2 + scale(1);
    if (row.kind == InlineKind::Equal) {
        fill(dc, 0, y, textLeft - charWidth_ / 2, bottom, kGutter);
    } else {
        fill(dc, 0, y, width, bottom, added ? kAdded : kRemoved);
        drawSign(dc, textLeft - charWidth_ * 3 / 2, y, added);
    }
    if (row.left >= 0) {
        drawNumber(dc, numberLeft, y, row.left);
    }
    if (row.right >= 0) {
        drawNumber(dc, numberLeft + numberWidth, y, row.right);
    }
    drawText(dc, textLeft, y, width, comparison_.text(side).line(added ? row.right : row.left), marks[side],
        added ? kAddedWord : kRemovedWord);
}

// Overview of the whole comparison: every change, plus the part now on screen.
void DiffView::paintStrip(const HDC dc, const RECT& client) {
    const int left = client.right - stripWidth(), right = client.right, total = totalRows();
    fill(dc, left, 0, right, client.bottom, kEmpty);
    if (total == 0) {
        return;
    }
    const int height = static_cast<int>(std::min<LONGLONG>(client.bottom, static_cast<LONGLONG>(total) * rowHeight_));
    const auto toY   = [&](const int row) { return MulDiv(row, height, total); };
    fill(dc, left, toY(top_), right, toY(std::min(total, top_ + visibleRows())), kStripWindow);
    const int pad = scale(2), middle = (left + right) / 2;
    for (const Block& block : comparison_.blocks()) {
        bool removed = false, added = false;
        for (int r = block.rows.begin; r < block.rows.end && !(removed && added); ++r) {
            removed |= comparison_.rows()[static_cast<size_t>(r)].left >= 0;
            added |= comparison_.rows()[static_cast<size_t>(r)].right >= 0;
        }
        const Range range = blockRange(block);
        const int y0 = toY(range.begin), y1 = std::max(y0 + pad, toY(range.end));
        if (removed) {
            fill(dc, left + pad, y0, added ? middle : right - pad, y1, kStripRemoved);
        }
        if (added) {
            fill(dc, removed ? middle : left + pad, y0, right - pad, y1, kStripAdded);
        }
    }
}

void DiffView::drawNumber(const HDC dc, const int x, const int y, const int line) {
    const std::wstring s = std::to_wstring(line + 1);
    const int length     = static_cast<int>(s.size());
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kNumber);
    TextOutW(dc, x + (digits() - length) * charWidth_, y, s.c_str(), length);
}

// Draws the part of a line that is on screen, so very long lines stay fast.
void DiffView::drawText(const HDC dc, const int x, const int y, const int right, const std::u16string_view s,
    const std::vector<Range>& marks, const COLORREF markColor) {
    if (right <= x) {
        return;
    }
    const size_t needed = static_cast<size_t>((right - x) / std::max(1, charWidth_ / 2) + 8);
    chars_.clear();
    sources_.clear(); // for each drawn character, its index in s
    int column = 0;
    for (size_t i = 0; i < s.size() && chars_.size() < needed; ++i) {
        const int width = s[i] == u'\t' ? kTabWidth - column % kTabWidth : 1;
        for (int k = 0; k < width; ++k, ++column) {
            if (column < column_) {
                continue;
            }
            chars_ += s[i] < u' ' ? L' ' : static_cast<wchar_t>(s[i]);
            sources_.push_back(static_cast<int>(i));
        }
    }
    if (chars_.empty()) {
        return;
    }
    const int count = static_cast<int>(chars_.size());
    extents_.resize(chars_.size());
    SIZE size;
    GetTextExtentExPointW(dc, chars_.c_str(), count, 0, nullptr, extents_.data(), &size);

    for (const Range& mark : marks) {
        const auto first = std::lower_bound(sources_.begin(), sources_.end(), mark.begin) - sources_.begin();
        const auto last  = std::lower_bound(sources_.begin(), sources_.end(), mark.end) - sources_.begin();
        if (first == last) {
            continue;
        }
        const int from = x + (first > 0 ? extents_[static_cast<size_t>(first - 1)] : 0);
        const int to   = std::min(right, x + extents_[static_cast<size_t>(last - 1)]);
        if (from < to) {
            fill(dc, from, y, to, y + rowHeight_, markColor);
        }
    }
    const RECT clip{x, y, right, y + rowHeight_};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kText);
    ExtTextOutW(dc, x, y, ETO_CLIPPED, &clip, chars_.c_str(), static_cast<UINT>(count), nullptr);
}
