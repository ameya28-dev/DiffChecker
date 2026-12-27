#include "platform/win32/settings.hpp"

#include <algorithm>

#include "platform/win32/windows_api.hpp"

namespace {

    constexpr wchar_t kKey[] = L"Software\\DiffChecker";

    int readNumber(const wchar_t* const name, const int fallback) {
        DWORD value = 0, size = sizeof value;
        const LSTATUS result = RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
        return result == ERROR_SUCCESS ? static_cast<int>(value) : fallback;
    }

    void writeNumber(const wchar_t* const name, const int value) {
        const auto number = static_cast<DWORD>(value);
        RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &number, sizeof number);
    }

} // namespace

Settings loadSettings() {
    Settings s;
    wchar_t family[LF_FACESIZE]{};
    DWORD size = sizeof family;
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"FontFamily", RRF_RT_REG_SZ, nullptr, family, &size) == ERROR_SUCCESS
        && family[0] != L'\0') {
        s.fontFamily = family;
    }
    s.fontSize   = std::clamp(readNumber(L"FontSize", s.fontSize), 40, 1000);
    s.fontWeight = std::clamp(readNumber(L"FontWeight", s.fontWeight), 100, 900);
    s.fontItalic = readNumber(L"FontItalic", 0) != 0;
    s.theme      = themeChoice(readNumber(L"Theme", 0));
    return s;
}

void saveSettings(const Settings& settings) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, L"FontFamily", REG_SZ, settings.fontFamily.c_str(),
        static_cast<DWORD>((settings.fontFamily.size() + 1) * sizeof(wchar_t)));
    writeNumber(L"FontSize", settings.fontSize);
    writeNumber(L"FontWeight", settings.fontWeight);
    writeNumber(L"FontItalic", settings.fontItalic ? 1 : 0);
    writeNumber(L"Theme", static_cast<int>(settings.theme));
}
