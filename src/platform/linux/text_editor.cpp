#include "platform/linux/text_editor.hpp"

#include <algorithm>
#include <string_view>

#include "core/text_decoding.hpp"
#include "core/unicode.hpp"
#include "platform/linux/gtk_util.hpp"

namespace {

    constexpr int kExtraLines      = 50; // coloured above and below what is on screen
    constexpr TextStyle kColored[] = {TextStyle::Comment, TextStyle::Keyword, TextStyle::Name, TextStyle::String,
        TextStyle::Number, TextStyle::Directive};

    std::string tagName(const TextStyle style) {
        return "style" + std::to_string(static_cast<int>(style));
    }

    GtkTextBuffer* createBuffer() {
        GtkTextBuffer* const buffer = gtk_text_buffer_new(nullptr);
        for (const TextStyle style : kColored) {
            gtk_text_buffer_create_tag(buffer, tagName(style).c_str(), nullptr); // setTheme gives it a colour
        }
        return buffer;
    }

    // GTK counts characters, not UTF-16 units.
    int characters(const std::u16string_view s) {
        return static_cast<int>(std::ranges::count_if(s, [](const char16_t c) { return !isLowSurrogate(c); }));
    }

} // namespace

TextEditor::TextEditor() : scroller_(gtk_scrolled_window_new()), view_(gtk_text_view_new()) {
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view_), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view_), 6);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller_), view_);
    const UniqueObject<GtkTextBuffer> first(createBuffer());
    useBuffer(first.get());

    connect(
        view_, "realize", // when its font is known
        +[](GtkWidget*, const gpointer editor) { static_cast<TextEditor*>(editor)->updateTabs(); }, this);
    GtkAdjustment* const vertical = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
    for (const char* const signal : {"value-changed", "changed"}) { // it scrolled, or its size changed
        connect(
            vertical, signal,
            +[](GtkAdjustment*, const gpointer editor) { static_cast<TextEditor*>(editor)->colorVisibleLines(); },
            this);
    }
}

GtkTextBuffer* TextEditor::buffer() const {
    return gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
}

// Makes tabs as wide as in the diff.
void TextEditor::updateTabs() const {
    const UniqueObject<PangoLayout> spaces(gtk_widget_create_pango_layout(view_, std::string(kTabWidth, ' ').c_str()));
    if (font_) {
        pango_layout_set_font_description(spaces.get(), font_.get());
    }
    int width = 0;
    pango_layout_get_pixel_size(spaces.get(), &width, nullptr);
    PangoTabArray* const tabs = pango_tab_array_new_with_positions(1, TRUE, PANGO_TAB_LEFT, width);
    gtk_text_view_set_tabs(GTK_TEXT_VIEW(view_), tabs);
    pango_tab_array_free(tabs);
}

void TextEditor::setFont(const PangoFontDescription* const font) {
    font_.reset(font ? pango_font_description_copy(font) : nullptr);
    if (font_ || gtk_widget_get_realized(view_)) {
        updateTabs();
    }
}

void TextEditor::setTheme(const Theme& theme) const {
    GtkTextTagTable* const tags = gtk_text_buffer_get_tag_table(buffer());
    for (const TextStyle style : kColored) {
        const GdkRGBA rgba = toRgba(theme.styled(style));
        g_object_set(gtk_text_tag_table_lookup(tags, tagName(style).c_str()), "foreground-rgba", &rgba, nullptr);
    }
}

void TextEditor::useBuffer(GtkTextBuffer* const newBuffer) {
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(view_), newBuffer);
    connect(
        newBuffer, "changed",
        +[](GtkTextBuffer*, const gpointer editor) { static_cast<TextEditor*>(editor)->onBufferChanged(); }, this);
}

void TextEditor::onBufferChanged() {
    textChanged();
    if (!settingText_ && onEdited) {
        onEdited();
    }
}

void TextEditor::focus() const {
    gtk_widget_grab_focus(view_);
}

void TextEditor::setText(const std::u16string& newText) {
    const std::string utf8 = toUtf8(newText);
    settingText_           = true;
    gtk_text_buffer_set_text(buffer(), utf8.data(), static_cast<int>(utf8.size()));
    settingText_ = false;
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(buffer(), &start);
    gtk_text_buffer_place_cursor(buffer(), &start);
}

std::u16string TextEditor::text() const {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buffer(), &start, &end);
    const UniqueString text(gtk_text_buffer_get_text(buffer(), &start, &end, TRUE));
    return fromUtf8(text.get()).value_or(std::u16string());
}

bool TextEditor::isEmpty() const {
    return gtk_text_buffer_get_char_count(buffer()) == 0;
}

void TextEditor::swapTexts(TextEditor& other) {
    // The views keep the buffers alive, so hold on to them while exchanging them.
    const UniqueObject<GtkTextBuffer> mine(GTK_TEXT_BUFFER(g_object_ref(buffer())));
    const UniqueObject<GtkTextBuffer> others(GTK_TEXT_BUFFER(g_object_ref(other.buffer())));
    g_signal_handlers_disconnect_by_data(mine.get(), this);
    g_signal_handlers_disconnect_by_data(others.get(), &other);
    useBuffer(others.get());
    other.useBuffer(mine.get());
    textChanged();
    other.textChanged();
}

void TextEditor::setColors(EditorColors& colors, const Side side) {
    colors_  = &colors;
    side_    = side;
    colored_ = {};
    colorVisibleLines();
}

void TextEditor::textChanged() {
    colors_ = nullptr;
}

void TextEditor::colorVisibleLines() {
    if (!colors_ || colors_->text(side_).count() == 0) {
        return;
    }
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(GTK_TEXT_VIEW(view_), &visible);
    GtkTextIter top, bottom;
    gtk_text_view_get_line_at_y(GTK_TEXT_VIEW(view_), &top, visible.y, nullptr);
    gtk_text_view_get_line_at_y(GTK_TEXT_VIEW(view_), &bottom, visible.y + visible.height, nullptr);
    const int count = colors_->text(side_).count();
    const int begin = std::min(gtk_text_iter_get_line(&top), count - 1);
    const int end   = std::min(gtk_text_iter_get_line(&bottom) + 1, count);
    if (begin >= colored_.begin && end <= colored_.end) {
        return;
    }
    colored_ = {std::max(0, begin - kExtraLines), std::min(count, end + kExtraLines)};
    colorLines(colored_);
}

void TextEditor::colorLines(const Range lines) {
    GtkTextBuffer* const target = buffer();
    GtkTextIter begin, end;
    gtk_text_buffer_get_iter_at_line(target, &begin, lines.begin);
    gtk_text_buffer_get_iter_at_line(target, &end, lines.end);
    if (lines.end >= gtk_text_buffer_get_line_count(target)) {
        gtk_text_buffer_get_end_iter(target, &end);
    }
    for (const TextStyle style : kColored) {
        gtk_text_buffer_remove_tag_by_name(target, tagName(style).c_str(), &begin, &end);
    }
    for (int line = lines.begin; line < lines.end; ++line) {
        const std::u16string_view content = colors_->text(side_).line(line);
        for (const StyledRun& run : colors_->runs(side_, line)) {
            const auto from = static_cast<size_t>(run.begin), length = static_cast<size_t>(run.end - run.begin);
            const int start = characters(content.substr(0, from));
            gtk_text_buffer_get_iter_at_line_offset(target, &begin, line, start);
            gtk_text_buffer_get_iter_at_line_offset(
                target, &end, line, start + characters(content.substr(from, length)));
            gtk_text_buffer_apply_tag_by_name(target, tagName(run.style).c_str(), &begin, &end);
        }
    }
}
