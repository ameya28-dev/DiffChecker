#ifndef DIFFCHECKER_PLATFORM_WIN32_SETTINGS_HPP
#define DIFFCHECKER_PLATFORM_WIN32_SETTINGS_HPP

#include <string>

#include "app/theme.hpp"

// What the user chose for how the app looks. It is kept in the registry, for this user only.
struct Settings {
    std::wstring fontFamily = L"Consolas";
    int fontSize            = 100; // in tenths of a point
    int fontWeight          = 400; // 700 is bold
    bool fontItalic         = false;
    ThemeChoice theme       = ThemeChoice::System;
};

Settings loadSettings();
void saveSettings(const Settings& settings);

#endif // DIFFCHECKER_PLATFORM_WIN32_SETTINGS_HPP
