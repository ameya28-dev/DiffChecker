#ifndef DIFFCHECKER_APP_THEME_HPP
#define DIFFCHECKER_APP_THEME_HPP

#include <array>
#include <string_view>

#include "app/canvas.hpp"
#include "core/languages.hpp"

struct Theme {
    Color background, text, number;
    Color gutter, empty, divider;
    Color removed, removedWord, removedSign;
    Color added, addedWord, addedSign;
    Color current, stripWindow, stripRemoved, stripAdded;
    Color comment, keyword, name, string, numeral, directive;

    Color styled(TextStyle style) const; // readable on every background above
};

const Theme& lightTheme();
const Theme& darkTheme();

enum class ThemeChoice { System, Light, Dark };

constexpr std::array<std::u16string_view, 3> kThemeChoices = {u"System theme", u"Light", u"Dark"};

// Anything unknown, such as from a damaged settings file, becomes System.
ThemeChoice themeChoice(int index);

#endif // DIFFCHECKER_APP_THEME_HPP
