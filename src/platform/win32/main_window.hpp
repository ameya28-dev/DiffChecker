#ifndef DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP
#define DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP

#include <array>
#include <optional>
#include <string>

#include "app/documents.hpp"
#include "app/editor_colors.hpp"
#include "platform/win32/diff_view.hpp"
#include "platform/win32/settings.hpp"
#include "platform/win32/text_editor.hpp"
#include "platform/win32/win32_util.hpp"
#include "platform/win32/windows_api.hpp"

// The application window: a toolbar, two text panes to edit, and the diff view.
class MainWindow {
public:
    bool create(HINSTANCE instance, int showCommand);
    void openFromCommandLine();
    int run() const;

    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    HWND hwnd_ = nullptr;

private:
    struct Pane {
        TextEditor editor;
        HWND label     = nullptr;
        HWND open      = nullptr;
        bool recolored = false; // whether the colours are for the current text
    };

    int scale(int value) const {
        return MulDiv(value, dpi_, 96);
    }

    HWND control(const wchar_t* className, const wchar_t* text, DWORD style, int id);

    bool onCreate();
    void onCommand(int id, int notification);
    void onDrop(HDROP drop);
    void onEdited(Side side);
    void updateFonts();
    bool wantsDark() const;
    void updateTheme();
    void chooseFont();
    std::optional<LRESULT> handleDark(UINT message, WPARAM w, LPARAM l) const; // what is drawn differently when dark
    void layout();

    void showDiff();
    void showEditors();
    void refreshDiff(); // compares again if the diff is showing
    void setEditText(Side side, const std::u16string& text);
    void recolorEditors();
    bool loadFile(Side side, const std::wstring& path);
    void chooseFile(Side side);
    void onLanguageChosen();
    void applyLanguages(); // to the diff
    void swapSides();
    void copyDiff();

    void updateLabel(Side side) const;
    void updateStatus();

    HINSTANCE instance_ = nullptr;
    std::array<Pane, 2> panes_;
    Documents documents_;
    EditorColors editorColors_;
    DiffView view_;
    HWND status_   = nullptr;
    HWND font_     = nullptr;
    HWND theme_    = nullptr;
    HWND language_ = nullptr;
    UniqueFont uiFont_, monoFont_;
    UniqueBrush darkBrush_;
    Settings settings_;
    bool dark_ = false;
    Options options_;
    int dpi_          = 96;
    bool showingDiff_ = false;
};

#endif // DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP
