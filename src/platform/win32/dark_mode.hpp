#ifndef DIFFCHECKER_PLATFORM_WIN32_DARK_MODE_HPP
#define DIFFCHECKER_PLATFORM_WIN32_DARK_MODE_HPP

#include "platform/win32/windows_api.hpp"

// Windows draws its classic controls dark only when asked, one by one. The text colours are still up to the app.

constexpr COLORREF kDarkWindow = RGB(43, 43, 43), kDarkText = RGB(230, 230, 230);

bool systemIsDark();
bool highContrastIsOn(); // then the user's own colours must stay

void setDarkTitleBar(HWND window, bool dark);
void setDarkMenus(bool dark);
void setDarkControl(HWND control, bool dark); // also scroll bars and drop-down lists

// Handles NM_CUSTOMDRAW for a check box, because Windows would draw its text black.
LRESULT drawDarkCheckBox(const NMCUSTOMDRAW& draw);

#endif // DIFFCHECKER_PLATFORM_WIN32_DARK_MODE_HPP
