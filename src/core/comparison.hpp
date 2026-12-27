#ifndef DIFFCHECKER_CORE_COMPARISON_HPP
#define DIFFCHECKER_CORE_COMPARISON_HPP

#include <array>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

inline constexpr int kTabWidth = 4;

enum Side { Left = 0, Right = 1 };

struct Options {
    bool ignoreWhitespace = false;
    bool ignoreCase       = false;
};

struct Range { // half-open: [begin, end)
    int begin = 0;
    int end   = 0;
};

// A text split into lines, plus a case-folded copy used for comparing.
class TextLines {
public:
    TextLines() = default;
    TextLines(std::u16string text, bool foldCase);

    int count() const {
        return static_cast<int>(lines_.size());
    }

    std::u16string_view line(int i) const {
        return slice(text_, i);
    }

    std::u16string_view folded(int i) const {
        return slice(folded_.empty() ? text_ : folded_, i);
    }

    // Where a line begins in the text.
    int start(const int i) const {
        return lines_[static_cast<size_t>(i)].begin;
    }

    int lineAt(int position) const; // the text must not be empty

    // Also true for empty text.
    bool endsWithNewline() const {
        return endsWithNewline_;
    }

private:
    std::u16string_view slice(const std::u16string& s, int i) const;

    std::u16string text_;
    std::u16string folded_; // empty when case matters
    std::vector<Range> lines_;
    bool endsWithNewline_ = true;
};

// One row of the side-by-side view. A line number of -1 means "nothing on this side".
struct Row {
    int left     = -1;
    int right    = -1;
    bool changed = false;
    bool similar = false; // both sides exist and are alike enough for word highlights
};

enum class InlineKind { Equal, Removed, Added };

struct InlineRow {
    int left        = -1;
    int right       = -1;
    int row         = 0; // index of the matching side-by-side row
    InlineKind kind = InlineKind::Equal;
};

struct Block { // one run of consecutive changes, located in both views
    Range rows;
    Range inlineRows;
};

struct Stats {
    int changed = 0, removed = 0, added = 0;
};

class Comparison {
public:
    using Highlights = std::array<std::vector<Range>, 2>;

    Comparison() = default;
    Comparison(std::u16string left, std::u16string right, Options options);

    const TextLines& text(Side side) const {
        return texts_[side];
    }

    const std::vector<Row>& rows() const {
        return rows_;
    }

    const std::vector<InlineRow>& inlineRows() const {
        return inlineRows_;
    }

    const std::vector<Block>& blocks() const {
        return blocks_;
    }

    int maxColumns() const {
        return maxColumns_;
    }

    Stats stats() const;

    // Changed character ranges within a row. Computed on first use, then cached.
    const Highlights& highlights(int rowIndex) const;

    std::u16string unifiedDiff(std::u16string_view leftName, std::u16string_view rightName) const;

private:
    void addBlock(Range left, Range right);
    void addUnpaired(Range left, Range right);

    Options options_;
    std::array<TextLines, 2> texts_;
    std::vector<Row> rows_;
    std::vector<InlineRow> inlineRows_;
    std::vector<Block> blocks_;
    int maxColumns_ = 0;
    mutable std::unordered_map<int, Highlights> highlightCache_;
};

#endif // DIFFCHECKER_CORE_COMPARISON_HPP
