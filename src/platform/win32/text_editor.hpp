#ifndef DIFFCHECKER_PLATFORM_WIN32_TEXT_EDITOR_HPP
#define DIFFCHECKER_PLATFORM_WIN32_TEXT_EDITOR_HPP

#include <memory>
#include <string>

#include "app/editor_colors.hpp"
#include "app/theme.hpp"
#include "platform/win32/windows_api.hpp"

struct ComRelease {
    void operator()(IUnknown* const object) const {
        object->Release();
    }
};

// A pane for editing plain text. It is a rich edit control, because an ordinary edit control has only one text colour.
// It tells its parent about changes with EN_CHANGE.
class TextEditor {
public:
    HWND create(HWND parent, int id, HINSTANCE instance);

    HWND hwnd() const {
        return hwnd_;
    }

    // These two need setColors again afterwards.
    void setFont(HFONT font, int dpi);
    void setTheme(const Theme& theme);
    void setText(const std::u16string& newText); // does not send EN_CHANGE
    std::u16string text() const; // with CRLF line breaks
    std::u16string textForColors() const; // positions in it are the control's own
    bool isEmpty() const;
    void selectAll() const;

    // Colours the lines on screen now, and others when they scroll into view. `colors` must outlive the editor.
    void setColors(EditorColors& colors, Side side);
    void textChanged(); // stops colouring until setColors, because positions are now different

private:
    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR self);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    bool onControlKey(WPARAM key) const;
    void copy(bool andDelete) const;
    void paste() const;
    void showMenu(POINT position) const;
    void colorVisibleLines();
    void colorLines(Range lines);
    void applyFormat() const;
    void enableEvents(bool enabled) const;

    HWND hwnd_ = nullptr;
    std::unique_ptr<ITextDocument, ComRelease> document_;
    const Theme* theme_   = &lightTheme();
    long weight_          = FW_NORMAL;
    EditorColors* colors_ = nullptr;
    Side side_            = Left;
    Range colored_; // lines that already have their colours
};

#endif // DIFFCHECKER_PLATFORM_WIN32_TEXT_EDITOR_HPP
