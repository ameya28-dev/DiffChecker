#ifndef DIFFCHECKER_APP_DIFF_VIEWER_HPP
#define DIFFCHECKER_APP_DIFF_VIEWER_HPP

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "app/canvas.hpp"
#include "app/theme.hpp"
#include "core/comparison.hpp"
#include "core/highlighter.hpp"
#include "core/languages.hpp"

enum class Scroll {
    LineUp,
    LineDown,
    PageUp,
    PageDown,
    Top,
    Bottom,
    ColumnsLeft,
    ColumnsRight,
    PageLeft,
    PageRight,
    LineStart,
    LineEnd
};

// Shows a Comparison, side by side or inline: scrolling, moving between differences, and drawing. It knows nothing
// about windows. After any change, the platform redraws and updates its scroll bars.
class DiffViewer {
public:
    void setComparison(Comparison newComparison); // also jumps to the first difference

    // The language of each side, for colouring the text. A new comparison starts as plain text.
    void setLanguages(const std::array<const Language*, 2>& languages);

    const Comparison& comparison() const {
        return comparison_;
    }

    bool isInline() const {
        return inline_;
    }

    void setTheme(const Theme& theme) { // starts out light
        theme_ = &theme;
    }

    void setInline(bool on);
    void setSize(int width, int height);

    // The size of a character and of a line of text in the platform's font. At 96 dpi one unit is one pixel.
    void setFont(int charWidth, int lineHeight, int dpi);

    // -1 when there are no differences.
    int currentBlock() const {
        return current_;
    }

    void goToBlock(int index); // wraps around at both ends

    void scroll(Scroll request);
    void scrollTo(int newTop, int newColumn);
    void scrollBy(int rows, int columns);

    // The strip at the right edge shows the whole comparison. Dragging in it scrolls.
    bool isInStrip(int x) const;
    void dragStrip(int y);

    int top() const {
        return top_;
    }

    int column() const {
        return column_;
    }

    int totalRows() const;
    int totalColumns() const;
    int visibleRows() const;
    int visibleColumns() const;

    void paint(Canvas& canvas);

private:
    int scale(int value) const;

    Range blockRange(const Block& block) const {
        return inline_ ? block.inlineRows : block.rows;
    }

    int digits() const;
    int gutterWidth() const;
    int stripWidth() const;

    void paintSideBySideRow(Canvas& canvas, int index, int y, int width);
    void paintInlineRow(Canvas& canvas, int index, int y, int width);
    void paintStrip(Canvas& canvas) const;
    void drawSign(Canvas& canvas, int x, int y, bool added) const;
    void drawNumber(Canvas& canvas, int x, int y, int line) const;
    void drawLine(
        Canvas& canvas, const Rect& area, Side side, int line, const std::vector<Range>& marks, Color markColor);
    void drawText(Canvas& canvas, const Rect& area) const;

    const Theme* theme_ = &lightTheme();
    Comparison comparison_;
    std::array<Highlighter, 2> highlighters_;
    bool inline_ = false;
    int width_ = 0, height_ = 0;
    int dpi_ = 96, charWidth_ = 8, rowHeight_ = 16;
    int top_ = 0, column_ = 0, current_ = -1;
    // Scratch buffers reused for every line drawn.
    std::u16string chars_;
    std::vector<int> sources_, extents_;
    std::vector<TextStyle> styles_;
};

#endif // DIFFCHECKER_APP_DIFF_VIEWER_HPP
