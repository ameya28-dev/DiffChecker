#include "app/diff_viewer.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

#include "core/unicode.hpp"

namespace {

    constexpr Color kBackground{255, 255, 255}, kText{31, 35, 40}, kNumber{89, 99, 110};
    constexpr Color kGutter{246, 248, 250}, kEmpty{240, 242, 245}, kDivider{208, 215, 222};
    constexpr Color kRemoved{255, 235, 233}, kRemovedWord{255, 184, 176}, kRemovedSign{180, 30, 30};
    constexpr Color kAdded{230, 255, 236}, kAddedWord{151, 232, 170}, kAddedSign{20, 110, 45};
    constexpr Color kCurrent{9, 105, 218}, kStripWindow{214, 220, 228};
    constexpr Color kStripRemoved{224, 82, 82}, kStripAdded{46, 160, 67};

    constexpr int kColumnStep = 4;

    // value * numerator / denominator, rounded to nearest. For values that are not negative.
    int scaled(const int value, const int numerator, const int denominator) {
        const std::int64_t product = std::int64_t{value} * numerator;
        return static_cast<int>((product + denominator / 2) / denominator);
    }

} // namespace

Color textColor(const TextStyle style) {
    switch (style) {
    case TextStyle::Comment:
        return {75, 82, 90};
    case TextStyle::Keyword:
        return {0, 51, 179};
    case TextStyle::Name:
        return {0, 79, 92};
    case TextStyle::String:
        return {128, 40, 10};
    case TextStyle::Number:
        return {96, 38, 160};
    case TextStyle::Directive:
        return {130, 0, 110};
    case TextStyle::Plain:
        break;
    }
    return kText;
}

void DiffViewer::setComparison(Comparison newComparison) {
    comparison_   = std::move(newComparison);
    highlighters_ = {};
    current_      = -1;
    scrollTo(0, 0);
    goToBlock(0);
}

void DiffViewer::setLanguages(const std::array<const Language*, 2>& languages) {
    for (const Side side : {Left, Right}) {
        highlighters_[side] = Highlighter(comparison_.text(side), *languages[side]);
    }
}

void DiffViewer::setInline(const bool on) {
    inline_ = on;
    scrollTo(0, column_);
    goToBlock(std::max(0, current_));
}

void DiffViewer::setSize(const int width, const int height) {
    width_  = width;
    height_ = height;
    scrollTo(top_, column_);
}

void DiffViewer::setFont(const int charWidth, const int lineHeight, const int dpi) {
    dpi_       = dpi;
    charWidth_ = std::max(1, charWidth);
    rowHeight_ = std::max(1, lineHeight + scale(3));
    scrollTo(top_, column_);
}

void DiffViewer::goToBlock(const int index) {
    const int count = static_cast<int>(comparison_.blocks().size());
    if (count == 0) {
        return;
    }
    current_       = index < 0 ? count - 1 : index >= count ? 0 : index;
    const Range r  = blockRange(comparison_.blocks()[static_cast<size_t>(current_)]);
    const int page = visibleRows(), height = r.end - r.begin;
    int newTop = top_;
    if (r.begin < top_ || r.end > top_ + page) {
        newTop = height >= page - 2 ? r.begin - 1 : r.begin - (page - height) / 3;
    }
    scrollTo(newTop, column_);
}

void DiffViewer::scroll(const Scroll request) {
    switch (request) {
    case Scroll::LineUp:
        scrollBy(-1, 0);
        break;
    case Scroll::LineDown:
        scrollBy(1, 0);
        break;
    case Scroll::PageUp:
        scrollBy(-visibleRows(), 0);
        break;
    case Scroll::PageDown:
        scrollBy(visibleRows(), 0);
        break;
    case Scroll::Top:
        scrollTo(0, column_);
        break;
    case Scroll::Bottom:
        scrollTo(totalRows(), column_);
        break;
    case Scroll::ColumnsLeft:
        scrollBy(0, -kColumnStep);
        break;
    case Scroll::ColumnsRight:
        scrollBy(0, kColumnStep);
        break;
    case Scroll::PageLeft:
        scrollBy(0, -visibleColumns());
        break;
    case Scroll::PageRight:
        scrollBy(0, visibleColumns());
        break;
    case Scroll::LineStart:
        scrollTo(top_, 0);
        break;
    case Scroll::LineEnd:
        scrollTo(top_, totalColumns());
        break;
    }
}

void DiffViewer::scrollTo(const int newTop, const int newColumn) {
    top_    = std::max(0, std::min(newTop, totalRows() - visibleRows()));
    column_ = std::max(0, std::min(newColumn, totalColumns() - visibleColumns()));
}

void DiffViewer::scrollBy(const int rows, const int columns) {
    scrollTo(top_ + rows, column_ + columns);
}

bool DiffViewer::isInStrip(const int x) const {
    return x >= width_ - stripWidth();
}

void DiffViewer::dragStrip(const int y) {
    if (totalRows() == 0) {
        return;
    }
    const auto all   = std::int64_t{totalRows()} * rowHeight_;
    const int height = static_cast<int>(std::max<std::int64_t>(1, std::min<std::int64_t>(height_, all)));
    scrollTo(scaled(std::max(0, y), totalRows(), height) - visibleRows() / 2, column_);
}

int DiffViewer::totalRows() const {
    return static_cast<int>(inline_ ? comparison_.inlineRows().size() : comparison_.rows().size());
}

// The longest line, plus a little space after it.
int DiffViewer::totalColumns() const {
    return comparison_.maxColumns() + 2;
}

int DiffViewer::visibleRows() const {
    return std::max(1, height_ / rowHeight_);
}

int DiffViewer::visibleColumns() const {
    const int width = width_ - stripWidth();
    const int text  = inline_ ? width - gutterWidth() - (digits() + 1) * charWidth_ : width / 2 - gutterWidth();
    return std::max(1, text / charWidth_);
}

int DiffViewer::scale(const int value) const {
    return scaled(value, dpi_, 96);
}

int DiffViewer::digits() const {
    int n = std::max(comparison_.text(Left).count(), comparison_.text(Right).count()), d = 1;
    while (n > 9) {
        n /= 10, ++d;
    }
    return std::max(d, 3);
}

int DiffViewer::gutterWidth() const {
    return (digits() + 3) * charWidth_;
}

int DiffViewer::stripWidth() const {
    return scale(14);
}

void DiffViewer::paint(Canvas& canvas) {
    const int width = width_ - stripWidth();
    canvas.fill({0, 0, width_, height_}, kBackground);
    Range current{-1, -1};
    if (current_ >= 0) {
        current = blockRange(comparison_.blocks()[static_cast<size_t>(current_)]);
    }

    for (int i = top_, y = 0; y < height_ && i < totalRows(); ++i, y += rowHeight_) {
        if (inline_) {
            paintInlineRow(canvas, i, y, width);
        } else {
            paintSideBySideRow(canvas, i, y, width);
        }
        if (i >= current.begin && i < current.end) {
            canvas.fill({0, y, scale(3), y + rowHeight_}, kCurrent);
        }
    }
    if (!inline_) {
        canvas.fill({width / 2 - 1, 0, width / 2, height_}, kDivider);
    }
    paintStrip(canvas);
}

void DiffViewer::paintSideBySideRow(Canvas& canvas, const int index, const int y, const int width) {
    const Row& row                      = comparison_.rows()[static_cast<size_t>(index)];
    const Comparison::Highlights& marks = comparison_.highlights(index);
    const int bottom = y + rowHeight_, gutter = gutterWidth();
    for (const Side side : {Left, Right}) {
        const bool added = side == Right;
        const int x = added ? width / 2 : 0, right = added ? width : width / 2 - 1;
        const int line = added ? row.right : row.left;
        if (line < 0) {
            canvas.fill({x, y, right, bottom}, kEmpty);
            continue;
        }
        if (row.changed) {
            canvas.fill({x, y, right, bottom}, added ? kAdded : kRemoved);
            drawSign(canvas, x + gutter - charWidth_ * 3 / 2, y, added);
        } else {
            canvas.fill({x, y, x + gutter - charWidth_ / 2, bottom}, kGutter);
        }
        drawNumber(canvas, x + charWidth_ / 2 + scale(1), y, line);
        drawLine(canvas, {x + gutter, y, right, bottom}, side, line, marks[side], added ? kAddedWord : kRemovedWord);
    }
}

void DiffViewer::paintInlineRow(Canvas& canvas, const int index, const int y, const int width) {
    const InlineRow& row                = comparison_.inlineRows()[static_cast<size_t>(index)];
    const Comparison::Highlights& marks = comparison_.highlights(row.row);
    const bool added                    = row.kind == InlineKind::Added;
    const Side side                     = added ? Right : Left;
    const int bottom = y + rowHeight_, numberWidth = (digits() + 1) * charWidth_;
    const int textLeft = gutterWidth() + numberWidth, numberLeft = charWidth_ / 2 + scale(1);
    if (row.kind == InlineKind::Equal) {
        canvas.fill({0, y, textLeft - charWidth_ / 2, bottom}, kGutter);
    } else {
        canvas.fill({0, y, width, bottom}, added ? kAdded : kRemoved);
        drawSign(canvas, textLeft - charWidth_ * 3 / 2, y, added);
    }
    if (row.left >= 0) {
        drawNumber(canvas, numberLeft, y, row.left);
    }
    if (row.right >= 0) {
        drawNumber(canvas, numberLeft + numberWidth, y, row.right);
    }
    drawLine(canvas, {textLeft, y, width, bottom}, side, added ? row.right : row.left, marks[side],
        added ? kAddedWord : kRemovedWord);
}

// Overview of the whole comparison: every change, plus the part now on screen.
void DiffViewer::paintStrip(Canvas& canvas) const {
    const int left = width_ - stripWidth(), right = width_, total = totalRows();
    canvas.fill({left, 0, right, height_}, kEmpty);
    if (total == 0) {
        return;
    }
    const int height = static_cast<int>(std::min<std::int64_t>(height_, std::int64_t{total} * rowHeight_));
    const auto toY   = [&](const int row) { return scaled(row, height, total); };
    canvas.fill({left, toY(top_), right, toY(std::min(total, top_ + visibleRows()))}, kStripWindow);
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
            canvas.fill({left + pad, y0, added ? middle : right - pad, y1}, kStripRemoved);
        }
        if (added) {
            canvas.fill({removed ? middle : left + pad, y0, right - pad, y1}, kStripAdded);
        }
    }
}

void DiffViewer::drawSign(Canvas& canvas, const int x, const int y, const bool added) const {
    canvas.text(x, y, added ? u"+" : u"\x2212", added ? kAddedSign : kRemovedSign, {0, 0, width_, height_});
}

void DiffViewer::drawNumber(Canvas& canvas, const int x, const int y, const int line) const {
    const std::u16string s = decimal(line + 1);
    const int indent       = (digits() - static_cast<int>(s.size())) * charWidth_;
    canvas.text(x + indent, y, s, kNumber, {0, 0, width_, height_});
}

// Draws the part of a line that is on screen, so very long lines stay fast.
void DiffViewer::drawLine(Canvas& canvas, const Rect& area, const Side side, const int line,
    const std::vector<Range>& marks, const Color markColor) {
    if (area.right <= area.left) {
        return;
    }
    const std::u16string_view s = comparison_.text(side).line(line);
    const auto needed           = static_cast<size_t>((area.right - area.left) / std::max(1, charWidth_ / 2) + 8);
    chars_.clear();
    sources_.clear(); // for each drawn character, its index in s
    int position = 0; // in columns, from the start of the line
    for (size_t i = 0; i < s.size() && chars_.size() < needed; ++i) {
        const int width = s[i] == u'\t' ? kTabWidth - position % kTabWidth : 1;
        for (int k = 0; k < width; ++k, ++position) {
            if (position < column_) {
                continue;
            }
            chars_ += s[i] < u' ' ? u' ' : s[i];
            sources_.push_back(static_cast<int>(i));
        }
    }
    if (chars_.empty()) {
        return;
    }
    highlighters_[side].styleLine(line, static_cast<size_t>(sources_.back()) + 1, styles_);
    if (!marks.empty() || !styles_.empty()) {
        extents_.resize(chars_.size());
        canvas.measure(chars_, extents_);
    }
    for (const Range& mark : marks) {
        const auto first = std::lower_bound(sources_.begin(), sources_.end(), mark.begin) - sources_.begin();
        const auto last  = std::lower_bound(sources_.begin(), sources_.end(), mark.end) - sources_.begin();
        if (first == last) {
            continue;
        }
        const int from = area.left + (first > 0 ? extents_[static_cast<size_t>(first - 1)] : 0);
        const int to   = std::min(area.right, area.left + extents_[static_cast<size_t>(last - 1)]);
        if (from < to) {
            canvas.fill({from, area.top, to, area.bottom}, markColor);
        }
    }
    drawText(canvas, area);
}

// Draws chars_, with one call for each run of characters in the same style. Spaces fit in any run.
void DiffViewer::drawText(Canvas& canvas, const Rect& area) const {
    if (styles_.empty()) {
        canvas.text(area.left, area.top, chars_, kText, area);
        return;
    }
    const auto styleAt = [&](const size_t i) { return styles_[static_cast<size_t>(sources_[i])]; };
    for (size_t begin = 0; begin < chars_.size();) {
        if (chars_[begin] == u' ') {
            ++begin;
            continue;
        }
        const TextStyle style = styleAt(begin);
        size_t end            = begin + 1;
        while (end < chars_.size() && (chars_[end] == u' ' || styleAt(end) == style)) {
            ++end;
        }
        const int x = area.left + (begin > 0 ? extents_[begin - 1] : 0);
        if (x >= area.right) {
            return;
        }
        canvas.text(x, area.top, std::u16string_view(chars_).substr(begin, end - begin), textColor(style), area);
        begin = end;
    }
}
