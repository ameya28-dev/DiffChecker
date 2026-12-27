#include "platform/linux/appearance.hpp"

#include <array>
#include <filesystem>
#include <utility>

namespace {

    constexpr char kGroup[]       = "Appearance";
    constexpr char kPreferDark[]  = "gtk-application-prefer-dark-theme";
    constexpr char kColorScheme[] = "gtk-interface-color-scheme"; // since GTK 4.20, which also asks the desktop
    constexpr int kDarkScheme = 2, kLightScheme = 3; // values of GtkInterfaceColorScheme

    struct KeyFileFree {
        void operator()(GKeyFile* const file) const {
            g_key_file_unref(file);
        }
    };

    using UniqueKeyFile = std::unique_ptr<GKeyFile, KeyFileFree>;

    std::filesystem::path settingsFile() {
        return std::filesystem::path(g_get_user_config_dir()) / "diffchecker" / "settings.ini";
    }

    bool hasProperty(GtkSettings* const settings, const char* const name) {
        return g_object_class_find_property(G_OBJECT_GET_CLASS(settings), name) != nullptr;
    }

    std::string cssColor(const Color color) {
        return "rgb(" + std::to_string(color.red) + "," + std::to_string(color.green) + "," + std::to_string(color.blue)
             + ")";
    }

    std::string cssFont(const PangoFontDescription* const font) {
        std::string css = "font-family: \"";
        for (const char* c = pango_font_description_get_family(font); c && *c != '\0'; ++c) {
            if (*c == '"' || *c == '\\') {
                css += '\\';
            }
            css += *c;
        }
        css += "\"; font-weight: " + std::to_string(static_cast<int>(pango_font_description_get_weight(font)));
        css += pango_font_description_get_style(font) == PANGO_STYLE_NORMAL ? "; font-style: normal"
                                                                            : "; font-style: italic";
        if (const int size = pango_font_description_get_size(font); size > 0) {
            std::array<char, G_ASCII_DTOSTR_BUF_SIZE> points{}; // CSS needs a decimal point in every locale
            css += "; font-size: ";
            css += g_ascii_formatd(
                points.data(), static_cast<int>(points.size()), "%.2f", static_cast<double>(size) / PANGO_SCALE);
            css += "pt";
        }
        return css + ";";
    }

} // namespace

Appearance::Appearance() : settings_(gtk_settings_get_default()), css_(gtk_css_provider_new()) {
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css_.get()), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    load();
    applyChoice();
    update();
    for (const char* const name : {kPreferDark, kColorScheme}) {
        if (hasProperty(settings_, name)) {
            connect(
                settings_, (std::string("notify::") + name).c_str(),
                +[](GtkSettings*, GParamSpec*, const gpointer self) { static_cast<Appearance*>(self)->update(); },
                this);
        }
    }
}

Appearance::~Appearance() {
    g_signal_handlers_disconnect_by_data(settings_, this);
}

void Appearance::setFont(UniqueFont newFont) {
    font_ = std::move(newFont);
    save();
    update();
}

void Appearance::setChoice(const ThemeChoice newChoice) {
    choice_ = newChoice;
    save();
    applyChoice();
    update();
}

void Appearance::load() {
    const UniqueKeyFile file(g_key_file_new());
    if (!g_key_file_load_from_file(file.get(), settingsFile().c_str(), G_KEY_FILE_NONE, nullptr)) {
        return; // nothing chosen yet
    }
    choice_ = themeChoice(g_key_file_get_integer(file.get(), kGroup, "Theme", nullptr));
    const UniqueString name(g_key_file_get_string(file.get(), kGroup, "Font", nullptr));
    if (name && *name != '\0') {
        font_.reset(pango_font_description_from_string(name.get()));
    }
}

void Appearance::save() const {
    const UniqueKeyFile file(g_key_file_new());
    g_key_file_set_integer(file.get(), kGroup, "Theme", static_cast<int>(choice_));
    if (font_) {
        const UniqueString name(pango_font_description_to_string(font_.get()));
        g_key_file_set_string(file.get(), kGroup, "Font", name.get());
    }
    const std::filesystem::path path = settingsFile();
    GError* error                    = nullptr;
    g_mkdir_with_parents(path.parent_path().c_str(), 0700);
    if (!g_key_file_save_to_file(file.get(), path.c_str(), &error)) {
        const UniqueError owned(error);
        g_warning("Could not save the settings: %s", owned->message);
    }
}

// Tells GTK how to draw its own controls.
void Appearance::applyChoice() {
    const bool dark = choice_ == ThemeChoice::Dark;
    for (const char* const name : {kPreferDark, kColorScheme}) {
        if (!hasProperty(settings_, name)) {
            continue;
        }
        if (choice_ == ThemeChoice::System) {
            gtk_settings_reset_property(settings_, name);
        } else if (name == kPreferDark) {
            g_object_set(settings_, name, dark ? TRUE : FALSE, nullptr);
        } else {
            g_object_set(settings_, name, dark ? kDarkScheme : kLightScheme, nullptr);
        }
    }
}

void Appearance::update() {
    dark_ = choice_ == ThemeChoice::Dark;
    if (choice_ == ThemeChoice::System) {
        gboolean preferred = FALSE;
        int scheme         = 0;
        g_object_get(settings_, kPreferDark, &preferred, nullptr);
        if (hasProperty(settings_, kColorScheme)) {
            g_object_get(settings_, kColorScheme, &scheme, nullptr);
        }
        dark_ = scheme == kDarkScheme || (scheme != kLightScheme && preferred != FALSE);
    }
    std::string css = "textview.monospace, textview.monospace text { background-color: " + cssColor(theme().background)
                    + "; color: " + cssColor(theme().text) + "; }";
    if (font_) {
        css += " .monospace { " + cssFont(font_.get()) + " }";
    }
#if GTK_MINOR_VERSION >= 12
    gtk_css_provider_load_from_string(css_.get(), css.c_str());
#else
    gtk_css_provider_load_from_data(css_.get(), css.c_str(), -1);
#endif
    if (onChanged) {
        onChanged();
    }
}
