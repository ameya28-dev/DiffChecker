#include "app/editor_colors.hpp"

#include <algorithm>
#include <utility>

namespace {

    constexpr size_t kMaxColored = 1000; // characters in a line

} // namespace

void EditorColors::setText(const Side side, std::u16string newText) {
    texts_[side]     = TextLines(std::move(newText), false);
    languages_[side] = nullptr;
}

void EditorColors::update(const Documents& documents) {
    const std::array<const Language*, 2> languages = documents.languages(texts_[Left], texts_[Right]);
    for (const Side side : {Left, Right}) {
        if (languages_[side] != languages[side]) {
            languages_[side]    = languages[side];
            highlighters_[side] = Highlighter(texts_[side], *languages[side]);
        }
    }
}

std::vector<StyledRun> EditorColors::runs(const Side side, const int line) {
    std::vector<StyledRun> runs;
    highlighters_[side].styleLine(line, std::min(texts_[side].line(line).size(), kMaxColored), styles_);
    for (size_t begin = 0; begin < styles_.size();) {
        size_t end = begin + 1;
        while (end < styles_.size() && styles_[end] == styles_[begin]) {
            ++end;
        }
        if (styles_[begin] != TextStyle::Plain) {
            runs.push_back({static_cast<int>(begin), static_cast<int>(end), styles_[begin]});
        }
        begin = end;
    }
    return runs;
}
