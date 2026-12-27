#ifndef DIFFCHECKER_APP_EDITOR_COLORS_HPP
#define DIFFCHECKER_APP_EDITOR_COLORS_HPP

#include <array>
#include <string>
#include <vector>

#include "app/documents.hpp"
#include "core/comparison.hpp"
#include "core/highlighter.hpp"
#include "core/languages.hpp"

struct StyledRun { // characters [begin, end) of a line
    int begin = 0;
    int end   = 0;
    TextStyle style{};
};

// Finds what to colour in the two texts while they are being edited.
class EditorColors {
public:
    void setText(Side side, std::u16string newText);

    // Call after changing a text, a file or the chosen language, before asking for runs.
    void update(const Documents& documents);

    const TextLines& text(const Side side) const {
        return texts_[side];
    }

    // Leaves out plain text, and everything far into a very long line, to stay fast.
    std::vector<StyledRun> runs(Side side, int line);

private:
    std::array<TextLines, 2> texts_;
    std::array<Highlighter, 2> highlighters_;
    std::array<const Language*, 2> languages_{}; // null when the text has changed
    std::vector<TextStyle> styles_;
};

#endif // DIFFCHECKER_APP_EDITOR_COLORS_HPP
