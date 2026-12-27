#include "app/theme.hpp"

const Theme& lightTheme() {
    static constexpr Theme kTheme{
        .background   = {255, 255, 255},
        .text         = {31, 35, 40},
        .number       = {89, 99, 110},
        .gutter       = {246, 248, 250},
        .empty        = {240, 242, 245},
        .divider      = {208, 215, 222},
        .removed      = {255, 235, 233},
        .removedWord  = {255, 184, 176},
        .removedSign  = {180, 30, 30},
        .added        = {230, 255, 236},
        .addedWord    = {151, 232, 170},
        .addedSign    = {20, 110, 45},
        .current      = {9, 105, 218},
        .stripWindow  = {214, 220, 228},
        .stripRemoved = {224, 82, 82},
        .stripAdded   = {46, 160, 67},
        .comment      = {75, 82, 90},
        .keyword      = {0, 51, 179},
        .name         = {0, 79, 92},
        .string       = {128, 40, 10},
        .numeral      = {96, 38, 160},
        .directive    = {130, 0, 110},
    };
    return kTheme;
}

const Theme& darkTheme() {
    static constexpr Theme kTheme{
        .background   = {30, 31, 34},
        .text         = {220, 223, 228},
        .number       = {160, 168, 178},
        .gutter       = {38, 40, 44},
        .empty        = {37, 38, 42},
        .divider      = {60, 63, 68},
        .removed      = {68, 32, 34},
        .removedWord  = {122, 44, 46},
        .removedSign  = {255, 140, 135},
        .added        = {24, 54, 34},
        .addedWord    = {28, 78, 44},
        .addedSign    = {110, 220, 135},
        .current      = {90, 160, 250},
        .stripWindow  = {66, 70, 78},
        .stripRemoved = {224, 82, 82},
        .stripAdded   = {63, 175, 85},
        .comment      = {176, 185, 195},
        .keyword      = {140, 185, 255},
        .name         = {110, 210, 215},
        .string       = {245, 180, 140},
        .numeral      = {205, 170, 255},
        .directive    = {240, 160, 225},
    };
    return kTheme;
}

Color Theme::styled(const TextStyle style) const {
    switch (style) {
    case TextStyle::Comment:
        return comment;
    case TextStyle::Keyword:
        return keyword;
    case TextStyle::Name:
        return name;
    case TextStyle::String:
        return string;
    case TextStyle::Number:
        return numeral;
    case TextStyle::Directive:
        return directive;
    case TextStyle::Plain:
        break;
    }
    return text;
}

ThemeChoice themeChoice(const int index) {
    return index == 1 ? ThemeChoice::Light : index == 2 ? ThemeChoice::Dark : ThemeChoice::System;
}
