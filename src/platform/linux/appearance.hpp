#ifndef DIFFCHECKER_PLATFORM_LINUX_APPEARANCE_HPP
#define DIFFCHECKER_PLATFORM_LINUX_APPEARANCE_HPP

#include <functional>
#include <gtk/gtk.h>
#include <memory>
#include <string>

#include "app/theme.hpp"
#include "platform/linux/gtk_util.hpp"

struct FontFree {
    void operator()(PangoFontDescription* const font) const {
        pango_font_description_free(font);
    }
};

using UniqueFont = std::unique_ptr<PangoFontDescription, FontFree>;

// The font and the theme that the user chose. They are kept in a file in the user's configuration folder.
class Appearance {
public:
    Appearance(); // loads the saved choices and applies them
    Appearance(const Appearance&)            = delete;
    Appearance& operator=(const Appearance&) = delete;
    ~Appearance();

    // Null means GTK's own fixed-width font.
    const PangoFontDescription* font() const {
        return font_.get();
    }

    ThemeChoice choice() const {
        return choice_;
    }

    const Theme& theme() const {
        return dark_ ? darkTheme() : lightTheme();
    }

    void setFont(UniqueFont newFont);
    void setChoice(ThemeChoice newChoice);

    std::function<void()> onChanged; // after the font or the theme changes, also when the system's theme does

private:
    void load();
    void save() const;
    void applyChoice();
    void update();

    GtkSettings* settings_ = nullptr;
    UniqueObject<GtkCssProvider> css_;
    UniqueFont font_;
    ThemeChoice choice_ = ThemeChoice::System;
    bool dark_          = false;
};

#endif // DIFFCHECKER_PLATFORM_LINUX_APPEARANCE_HPP
