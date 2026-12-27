#ifndef DIFFCHECKER_PLATFORM_LINUX_TEXT_EDITOR_HPP
#define DIFFCHECKER_PLATFORM_LINUX_TEXT_EDITOR_HPP

#include <functional>
#include <gtk/gtk.h>
#include <string>

#include "app/editor_colors.hpp"
#include "app/theme.hpp"
#include "platform/linux/appearance.hpp"

// A scrolling pane for editing plain text, with colours.
class TextEditor {
public:
    TextEditor();
    TextEditor(const TextEditor&)            = delete;
    TextEditor& operator=(const TextEditor&) = delete;
    ~TextEditor()                            = default;

    // Belongs to the parent it is added to.
    GtkWidget* widget() const {
        return scroller_;
    }

    void focus() const;
    void setTheme(const Theme& theme) const;
    void setFont(const PangoFontDescription* font); // null for the default; CSS sets the font itself
    void setText(const std::u16string& newText); // does not call onEdited
    std::u16string text() const;
    bool isEmpty() const;
    void swapTexts(TextEditor& other); // with what can be undone in them

    // Colours the lines on screen now, and others when they scroll into view. `colors` must outlive the editor.
    void setColors(EditorColors& colors, Side side);
    void textChanged(); // stops colouring until setColors, because positions are now different

    std::function<void()> onEdited; // after the user changes the text

private:
    GtkTextBuffer* buffer() const;
    void updateTabs() const;
    void useBuffer(GtkTextBuffer* newBuffer);
    void onBufferChanged();
    void colorVisibleLines();
    void colorLines(Range lines);

    GtkWidget* scroller_ = nullptr;
    GtkWidget* view_     = nullptr;
    UniqueFont font_;
    EditorColors* colors_ = nullptr;
    Side side_            = Left;
    Range colored_; // lines that already have their colours
    bool settingText_ = false; // true while the program, not the user, changes the text
};

#endif // DIFFCHECKER_PLATFORM_LINUX_TEXT_EDITOR_HPP
