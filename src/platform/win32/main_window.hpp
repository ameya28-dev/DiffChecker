#ifndef DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP
#define DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP

#include <array>
#include <string>

#include "platform/win32/diff_view.hpp"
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
        HWND edit  = nullptr;
        HWND label = nullptr;
        HWND open  = nullptr;
        std::wstring path; // empty for pasted text
        std::wstring description; // encoding and line endings
        bool edited = false;
    };

    int scale(int value) const {
        return MulDiv(value, dpi_, 96);
    }

    HWND control(const wchar_t* className, const wchar_t* text, DWORD style, int id);

    void onCreate();
    void onCommand(int id, int notification);
    void onDrop(HDROP drop);
    void onEdited(Side side);
    void updateFonts();
    void layout();

    void showDiff();
    void showEditors();
    void refreshDiff(); // compares again if the diff is showing
    void setEditText(Side side, const std::u16string& text);
    bool loadFile(Side side, const std::wstring& path);
    void chooseFile(Side side);
    void swapSides();
    void copyDiff();

    void updateLabel(Side side) const;
    void updateStatus();

    HINSTANCE instance_ = nullptr;
    std::array<Pane, 2> panes_;
    DiffView view_;
    HWND status_ = nullptr;
    UniqueFont uiFont_, monoFont_;
    Options options_;
    int dpi_          = 96;
    bool showingDiff_ = false;
    bool settingText_ = false; // true while the program, not the user, changes a pane
};

#endif // DIFFCHECKER_PLATFORM_WIN32_MAIN_WINDOW_HPP
