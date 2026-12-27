#include "core/comparison.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <numeric>

#include "core/diff_engine.hpp"
#include "core/unicode.hpp"

namespace {

    bool isSpace(const char16_t c) {
        return c == u' ' || c == u'\t' || c == 0xA0 || c == 0x3000 || c == u'\f' || c == u'\v';
    }

    bool isWordChar(const char16_t c) {
        return c == u'_' || (!isSpace(c) && isLetterOrDigit(c));
    }

    // Gives equal strings the same id. The views passed in must outlive the interner.
    class Interner {
    public:
        explicit Interner(const bool ignoreWhitespace) : ids_(16, Hash{ignoreWhitespace}, Equal{ignoreWhitespace}) {}

        int id(const std::u16string_view s) {
            return ids_.try_emplace(s, static_cast<int>(ids_.size())).first->second;
        }

    private:
        struct Hash {
            bool skipSpace;

            size_t operator()(std::u16string_view s) const {
                std::uint64_t h = 14695981039346656037ull;
                for (const char16_t c : s) {
                    if (!skipSpace || !isSpace(c)) {
                        h = (h ^ c) * 1099511628211ull;
                    }
                }
                return static_cast<size_t>(h ^ (h >> 32));
            }
        };

        struct Equal {
            bool skipSpace;

            bool operator()(const std::u16string_view a, const std::u16string_view b) const {
                if (!skipSpace) {
                    return a == b;
                }
                size_t i = 0, j = 0;
                for (;;) {
                    while (i < a.size() && isSpace(a[i])) {
                        ++i;
                    }
                    while (j < b.size() && isSpace(b[j])) {
                        ++j;
                    }
                    if (i == a.size() || j == b.size()) {
                        return i == a.size() && j == b.size();
                    }
                    if (a[i++] != b[j++]) {
                        return false;
                    }
                }
            }
        };

        std::unordered_map<std::u16string_view, int, Hash, Equal> ids_;
    };

    // Calls f(begin, end) for each token: a word, a run of spaces, or one symbol.
    template <class F>
    void forEachToken(const std::u16string_view s, F f) {
        for (size_t begin = 0; begin < s.size();) {
            size_t end = begin + 1;
            if (isSpace(s[begin])) {
                while (end < s.size() && isSpace(s[end])) {
                    ++end;
                }
            } else if (isWordChar(s[begin])) {
                while (end < s.size() && isWordChar(s[end])) {
                    ++end;
                }
            } else if (isHighSurrogate(s[begin]) && end < s.size()) {
                ++end;
            }
            f(begin, end);
            begin = end;
        }
    }

    // A small fingerprint of the words in a line, for judging how alike two lines are.
    struct Fingerprint {
        static constexpr size_t kMaxChars = 4000;
        std::array<std::uint16_t, 64> buckets{};
        int total = 0;

        explicit Fingerprint(std::u16string_view s) {
            s = s.substr(0, kMaxChars);
            forEachToken(s, [&](const size_t begin, const size_t end) {
                if (isSpace(s[begin])) {
                    return;
                }
                const std::u16string_view word = s.substr(begin, end - begin);
                const auto mix    = [](const std::uint32_t hash, const char16_t c) { return hash * 31 + c; };
                const auto h      = std::accumulate(word.begin(), word.end(), std::uint32_t{0}, mix);
                const auto length = static_cast<std::uint16_t>(end - begin);
                auto& bucket      = buckets[(h * 2654435761u) >> 26];
                bucket            = static_cast<std::uint16_t>(bucket + length);
                total += length;
            });
        }

        [[nodiscard]] int similarity(const Fingerprint& other) const { // percent
            if (total == 0 || other.total == 0) {
                return 0;
            }
            const int common = std::transform_reduce(buckets.begin(), buckets.end(), other.buckets.begin(), 0,
                std::plus<>{}, [](const int a, const int b) { return std::min(a, b); });
            return 200 * common / (total + other.total);
        }
    };

    int displayColumns(const std::u16string_view s) {
        return std::accumulate(s.begin(), s.end(), 0, [](const int columns, const char16_t c) {
            return columns + (c == u'\t' ? kTabWidth - columns % kTabWidth : 1);
        });
    }

} // namespace

TextLines::TextLines(std::u16string text, const bool foldCase) : text_(std::move(text)) {
    if (foldCase && !text_.empty()) {
        folded_ = text_;
        toLower(folded_);
    }
    const int size = static_cast<int>(text_.size());
    int begin      = 0;
    for (int i = 0; i < size; ++i) {
        const char16_t c = text_[static_cast<size_t>(i)];
        if (c != u'\n' && c != u'\r') {
            continue;
        }
        lines_.push_back({begin, i});
        if (c == u'\r' && i + 1 < size && text_[static_cast<size_t>(i) + 1] == u'\n') {
            ++i;
        }
        begin = i + 1;
    }
    endsWithNewline_ = begin == size;
    if (!endsWithNewline_) {
        lines_.push_back({begin, size});
    }
}

int TextLines::lineAt(const int position) const {
    const auto after = std::upper_bound(
        lines_.begin(), lines_.end(), position, [](const int p, const Range& line) { return p < line.begin; });
    return std::max(0, static_cast<int>(after - lines_.begin()) - 1);
}

std::u16string_view TextLines::slice(const std::u16string& s, const int i) const {
    const Range r = lines_[static_cast<size_t>(i)];
    return std::u16string_view(s).substr(static_cast<size_t>(r.begin), static_cast<size_t>(r.end - r.begin));
}

Comparison::Comparison(std::u16string left, std::u16string right, Options options)
    : options_(options),
      texts_{TextLines(std::move(left), options.ignoreCase), TextLines(std::move(right), options.ignoreCase)} {
    Interner interner(options.ignoreWhitespace);
    std::array<std::vector<int>, 2> ids;
    for (const int side : {Left, Right}) {
        const TextLines& t = texts_[side];
        ids[side].reserve(static_cast<size_t>(t.count()));
        for (int i = 0; i < t.count(); ++i) {
            ids[side].push_back(interner.id(t.folded(i)));
            maxColumns_ = std::max(maxColumns_, displayColumns(t.line(i)));
        }
    }
    const DiffFlags flags = diffIds(ids[Left], ids[Right]);
    const int n = texts_[Left].count(), m = texts_[Right].count();
    for (int i = 0, j = 0; i < n || j < m;) {
        const int i0 = i, j0 = j;
        while (i < n && flags.left[static_cast<size_t>(i)]) {
            ++i;
        }
        while (j < m && flags.right[static_cast<size_t>(j)]) {
            ++j;
        }
        if (i > i0 || j > j0) {
            addBlock({i0, i}, {j0, j});
        } else {
            inlineRows_.push_back({i, j, static_cast<int>(rows_.size()), InlineKind::Equal});
            rows_.push_back({i++, j++, false, false});
        }
    }
}

// Puts unrelated changed lines next to each other so the view stays compact.
void Comparison::addUnpaired(Range left, Range right) {
    while (left.begin < left.end || right.begin < right.end) {
        Row row{-1, -1, true, false};
        if (left.begin < left.end) {
            row.left = left.begin++;
        }
        if (right.begin < right.end) {
            row.right = right.begin++;
        }
        rows_.push_back(row);
    }
}

// Lines up similar lines within a changed block, keeping them in order.
void Comparison::addBlock(Range left, Range right) {
    constexpr int kMinSimilarity = 45;
    constexpr double kMaxPairs   = 250000;
    const int n = left.end - left.begin, m = right.end - right.begin;
    Block block{{static_cast<int>(rows_.size()), 0}, {static_cast<int>(inlineRows_.size()), 0}};

    if (n > 0 && m > 0 && static_cast<double>(n) * m <= kMaxPairs) {
        std::vector<Fingerprint> a, b;
        for (int i = left.begin; i < left.end; ++i) {
            a.emplace_back(texts_[Left].folded(i));
        }
        for (int j = right.begin; j < right.end; ++j) {
            b.emplace_back(texts_[Right].folded(j));
        }

        const auto at = [m](const int i, const int j) {
            return static_cast<size_t>(i) * static_cast<size_t>(m + 1) + static_cast<size_t>(j);
        };
        std::vector<int> best(at(n, m) + 1), score(at(n, m) + 1);
        for (int i = n - 1; i >= 0; --i) {
            for (int j = m - 1; j >= 0; --j) {
                const int s     = a[static_cast<size_t>(i)].similarity(b[static_cast<size_t>(j)]);
                score[at(i, j)] = s;
                best[at(i, j)]  = std::max(best[at(i + 1, j)], best[at(i, j + 1)]);
                if (s >= kMinSimilarity) {
                    best[at(i, j)] = std::max(best[at(i, j)], best[at(i + 1, j + 1)] + s);
                }
            }
        }
        const Range l0 = left, r0 = right;
        for (int i = 0, j = 0; i < n && j < m;) {
            const int s = score[at(i, j)];
            if (s >= kMinSimilarity && best[at(i, j)] == best[at(i + 1, j + 1)] + s) {
                const int li = l0.begin + i++, ri = r0.begin + j++;
                addUnpaired({left.begin, li}, {right.begin, ri});
                rows_.push_back({li, ri, true, true});
                left.begin  = li + 1;
                right.begin = ri + 1;
            } else if (best[at(i, j)] == best[at(i + 1, j)]) {
                ++i;
            } else {
                ++j;
            }
        }
    }
    addUnpaired(left, right);

    block.rows.end = static_cast<int>(rows_.size());
    for (int r = block.rows.begin; r < block.rows.end; ++r) {
        if (const int l = rows_[static_cast<size_t>(r)].left; l >= 0) {
            inlineRows_.push_back({l, -1, r, InlineKind::Removed});
        }
    }
    for (int r = block.rows.begin; r < block.rows.end; ++r) {
        if (const int l = rows_[static_cast<size_t>(r)].right; l >= 0) {
            inlineRows_.push_back({-1, l, r, InlineKind::Added});
        }
    }
    block.inlineRows.end = static_cast<int>(inlineRows_.size());
    blocks_.push_back(block);
}

Stats Comparison::stats() const {
    Stats s;
    for (const Row& r : rows_) {
        if (!r.changed) {
            continue;
        }
        if (r.similar) {
            ++s.changed;
        } else {
            s.removed += r.left >= 0;
            s.added += r.right >= 0;
        }
    }
    return s;
}

const Comparison::Highlights& Comparison::highlights(const int rowIndex) const {
    static const Highlights none;
    const Row& row = rows_[static_cast<size_t>(rowIndex)];
    if (!row.similar) {
        return none;
    }
    const auto [entry, isNew] = highlightCache_.try_emplace(rowIndex);
    if (!isNew) {
        return entry->second;
    }

    Interner interner(options_.ignoreWhitespace);
    std::array<std::vector<int>, 2> ids;
    std::array<std::vector<Range>, 2> tokens;
    for (const int side : {Left, Right}) {
        const std::u16string_view s = texts_[side].folded(side == Left ? row.left : row.right);
        forEachToken(s, [&](const size_t begin, const size_t end) {
            if (options_.ignoreWhitespace && isSpace(s[begin])) {
                return;
            }
            tokens[side].push_back({static_cast<int>(begin), static_cast<int>(end)});
            ids[side].push_back(interner.id(s.substr(begin, end - begin)));
        });
    }
    const DiffFlags flags = diffIds(ids[Left], ids[Right]);
    for (const int side : {Left, Right}) {
        const std::vector<bool>& changed = side == Left ? flags.left : flags.right;
        std::vector<Range>& out          = entry->second[side];
        for (size_t i = 0; i < changed.size(); ++i) {
            if (!changed[i]) {
                continue;
            }
            if (!out.empty() && out.back().end == tokens[side][i].begin) {
                out.back().end = tokens[side][i].end;
            } else {
                out.push_back(tokens[side][i]);
            }
        }
    }
    return entry->second;
}

std::u16string Comparison::unifiedDiff(const std::u16string_view leftName, const std::u16string_view rightName) const {
    constexpr int kContext = 3;
    std::u16string out;
    out.append(u"--- ").append(leftName).append(u"\r\n+++ ").append(rightName).append(u"\r\n");

    const auto range = [](const int before, const int count) {
        return decimal(count > 0 ? before + 1 : before) + u"," + decimal(count);
    };
    int leftSeen = 0, rightSeen = 0; // lines before `position`
    int position = 0;
    for (size_t i = 0; i < blocks_.size();) {
        size_t last = i;
        while (last + 1 < blocks_.size()
               && blocks_[last + 1].inlineRows.begin - blocks_[last].inlineRows.end <= 2 * kContext) {
            ++last;
        }
        const int begin    = std::max(0, blocks_[i].inlineRows.begin - kContext);
        const int end      = std::min(static_cast<int>(inlineRows_.size()), blocks_[last].inlineRows.end + kContext);
        const auto countTo = [&](const int target, int& l, int& r) {
            for (; position < target; ++position) {
                l += inlineRows_[static_cast<size_t>(position)].left >= 0;
                r += inlineRows_[static_cast<size_t>(position)].right >= 0;
            }
        };
        countTo(begin, leftSeen, rightSeen);
        int leftCount = 0, rightCount = 0;
        countTo(end, leftCount, rightCount);
        out += u"@@ -" + range(leftSeen, leftCount) + u" +" + range(rightSeen, rightCount) + u" @@\r\n";

        for (int k = begin; k < end; ++k) {
            const InlineRow& r = inlineRows_[static_cast<size_t>(k)];
            const Side side    = r.kind == InlineKind::Added ? Right : Left;
            const int line     = side == Right ? r.right : r.left;
            out += r.kind == InlineKind::Equal ? u' ' : side == Right ? u'+' : u'-';
            out.append(texts_[side].line(line)).append(u"\r\n");
            if (line == texts_[side].count() - 1 && !texts_[side].endsWithNewline()) {
                out += u"\\ No newline at end of file\r\n";
            }
        }
        leftSeen += leftCount;
        rightSeen += rightCount;
        i = last + 1;
    }
    return out;
}
