#include "platform/win32/dark_mode.hpp"

#include <cwchar>
#include <iterator>
#include <string>

bool systemIsDark() {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

bool highContrastIsOn() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof contrast;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) != FALSE
        && (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

void setDarkTitleBar(const HWND window, const bool dark) {
    constexpr DWORD kImmersiveDarkMode = 20; // DWMWA_USE_IMMERSIVE_DARK_MODE, which older SDKs lack
    const BOOL on                      = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(window, kImmersiveDarkMode, &on, sizeof on);
}

// Windows has no public function for this. The number of this one has been the same since Windows 10 1903, and
// without it only the menus stay light.
void setDarkMenus(const bool dark) {
    using SetPreferredAppMode      = int(WINAPI*)(int);
    constexpr WORD kSetAppMode     = 135;
    constexpr int kForceDark       = 2;
    constexpr int kForceLight      = 3;
    const HMODULE library          = GetModuleHandleW(L"uxtheme.dll");
    const FARPROC function         = library ? GetProcAddress(library, MAKEINTRESOURCEA(kSetAppMode)) : nullptr;
    const auto setPreferredAppMode = reinterpret_cast<SetPreferredAppMode>(reinterpret_cast<void*>(function));
    if (setPreferredAppMode) {
        setPreferredAppMode(dark ? kForceDark : kForceLight);
    }
}

void setDarkControl(const HWND control, const bool dark) {
    wchar_t name[32]{};
    GetClassNameW(control, name, static_cast<int>(std::size(name)));
    const bool comboBox = lstrcmpiW(name, L"ComboBox") == 0;
    SetWindowTheme(control, !dark ? nullptr : comboBox ? L"DarkMode_CFD" : L"DarkMode_Explorer", nullptr);
    if (comboBox) {
        COMBOBOXINFO info{};
        info.cbSize = sizeof info;
        if (GetComboBoxInfo(control, &info)) {
            SetWindowTheme(info.hwndList, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
        }
    }
}

LRESULT drawDarkCheckBox(const NMCUSTOMDRAW& draw) {
    if (draw.dwDrawStage != CDDS_PREPAINT) {
        return CDRF_DODEFAULT;
    }
    const HWND box     = draw.hdr.hwndFrom;
    const HTHEME theme = OpenThemeData(box, L"Button");
    if (!theme) {
        return CDRF_DODEFAULT;
    }
    const bool checked = SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
    int state          = checked ? CBS_CHECKEDNORMAL : CBS_UNCHECKEDNORMAL;
    if ((draw.uItemState & CDIS_SELECTED) != 0) {
        state = checked ? CBS_CHECKEDPRESSED : CBS_UNCHECKEDPRESSED;
    } else if ((draw.uItemState & CDIS_HOT) != 0) {
        state = checked ? CBS_CHECKEDHOT : CBS_UNCHECKEDHOT;
    }
    SIZE size{};
    GetThemePartSize(theme, draw.hdc, BP_CHECKBOX, state, nullptr, TS_DRAW, &size);
    RECT area = draw.rc;
    SetDCBrushColor(draw.hdc, kDarkWindow);
    FillRect(draw.hdc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    const int top = area.top + (area.bottom - area.top - size.cy) / 2;
    const RECT mark{area.left, top, area.left + size.cx, top + size.cy};
    DrawThemeBackground(theme, draw.hdc, BP_CHECKBOX, state, &mark, nullptr);
    CloseThemeData(theme);

    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(box)) + 1, L'\0');
    GetWindowTextW(box, text.data(), static_cast<int>(text.size()));
    area.left = mark.right + size.cx / 4;
    SetBkMode(draw.hdc, TRANSPARENT);
    SetTextColor(draw.hdc, kDarkText);
    const bool hideKeys = (SendMessageW(box, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) != 0;
    const UINT format   = DT_SINGLELINE | DT_VCENTER | static_cast<UINT>(hideKeys ? DT_HIDEPREFIX : 0);
    DrawTextW(draw.hdc, text.c_str(), -1, &area, format);
    if ((draw.uItemState & CDIS_FOCUS) != 0 && (SendMessageW(box, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS) == 0) {
        DrawTextW(draw.hdc, text.c_str(), -1, &area, format | DT_CALCRECT);
        area.top    = draw.rc.top;
        area.bottom = draw.rc.bottom;
        DrawFocusRect(draw.hdc, &area);
    }
    return CDRF_SKIPDEFAULT;
}
