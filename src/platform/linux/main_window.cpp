#include "platform/linux/main_window.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "core/text_decoding.hpp"
#include "platform/linux/gtk_util.hpp"
#include "platform/unix/file_reader.hpp"

namespace {

    constexpr char kTitle[]   = "Diff Checker";
    constexpr char kCompare[] = "_Compare (F5)";
    constexpr char kEdit[]    = "_Edit text (Esc)";

    GtkWidget* newButton(const char* const text, const char* const action) {
        GtkWidget* const button = gtk_button_new_with_mnemonic(text);
        gtk_actionable_set_action_name(GTK_ACTIONABLE(button), action);
        return button;
    }

    GtkWidget* newViewButton(const char* const text, const char* const view) {
        GtkWidget* const button = gtk_toggle_button_new_with_mnemonic(text);
        gtk_actionable_set_action_target_value(GTK_ACTIONABLE(button), g_variant_new_string(view));
        gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.view");
        return button;
    }

    GtkWidget* newCheckBox(const char* const text, const char* const action) {
        GtkWidget* const box = gtk_check_button_new_with_mnemonic(text);
        gtk_actionable_set_action_name(GTK_ACTIONABLE(box), action);
        return box;
    }

    // A row of buttons that look like one control.
    GtkWidget* newGroup(GtkWidget* const first, GtkWidget* const second) {
        GtkWidget* const group = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(group, "linked");
        gtk_box_append(GTK_BOX(group), first);
        gtk_box_append(GTK_BOX(group), second);
        return group;
    }

    void setMargins(GtkWidget* const widget, const int horizontal, const int vertical) {
        gtk_widget_set_margin_start(widget, horizontal);
        gtk_widget_set_margin_end(widget, horizontal);
        gtk_widget_set_margin_top(widget, vertical);
        gtk_widget_set_margin_bottom(widget, vertical);
    }

    constexpr guint kRecolorDelay = 150; // milliseconds after the last change

    struct FileRequest { // which side an open file dialog is for
        MainWindow* window;
        Side side;
    };

} // namespace

MainWindow::MainWindow(GtkApplication* const application) : window_(gtk_application_window_new(application)) {
    gtk_window_set_title(GTK_WINDOW(window_), kTitle);
    gtk_window_set_default_size(GTK_WINDOW(window_), 1100, 700);
    addActions(application);
    gtk_window_set_titlebar(GTK_WINDOW(window_), createHeader());

    stack_ = gtk_stack_new();
    gtk_widget_set_vexpand(stack_, TRUE);
    gtk_stack_add_named(GTK_STACK(stack_), createEditors(), "editors");
    gtk_stack_add_named(GTK_STACK(stack_), view_.widget(), "diff");
    view_.onBlockChanged = [this] { updateStatus(); };

    status_ = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(status_), 0);
    gtk_label_set_ellipsize(GTK_LABEL(status_), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(status_, TRUE);
    GtkWidget* const bottomRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    setMargins(bottomRow, 8, 4);
    gtk_box_append(GTK_BOX(bottomRow), status_);
    std::vector<std::string> languages;
    std::ranges::transform(Documents::languageChoices(), std::back_inserter(languages), toUtf8);
    GtkWidget* const language = language_.create(GTK_WINDOW(window_), languages);
    gtk_widget_set_tooltip_text(language, "Language, for colouring the text");
    language_.onChosen = [this](const int choice) { onLanguageChosen(choice); };
    std::vector<std::string> themes;
    std::ranges::transform(kThemeChoices, std::back_inserter(themes), toUtf8);
    gtk_box_append(GTK_BOX(bottomRow), theme_.create(GTK_WINDOW(window_), themes));
    theme_.select(static_cast<int>(appearance_.choice()));
    theme_.onChosen = [this](const int choice) {
        appearance_.setChoice(themeChoice(choice));
        focusContent();
    };
    gtk_box_append(GTK_BOX(bottomRow), language);
    gtk_box_append(GTK_BOX(bottomRow), newCheckBox("Ignore w_hitespace", "win.ignore-whitespace"));
    gtk_box_append(GTK_BOX(bottomRow), newCheckBox("Ignore c_ase", "win.ignore-case"));

    GtkWidget* const content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(content), createFileRow());
    gtk_box_append(GTK_BOX(content), stack_);
    gtk_box_append(GTK_BOX(content), bottomRow);
    gtk_window_set_child(GTK_WINDOW(window_), content);

    // Captured before the editors see it, because they would insert the file's name as text.
    GtkDropTarget* const drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drop), GTK_PHASE_CAPTURE);
    connect(
        drop, "drop",
        +[](GtkDropTarget*, const GValue* const value, const double x, double, const gpointer window) -> gboolean {
            return static_cast<MainWindow*>(window)->onDrop(value, x) ? TRUE : FALSE;
        },
        this);
    gtk_widget_add_controller(window_, GTK_EVENT_CONTROLLER(drop));

    appearance_.onChanged = [this] { updateAppearance(); };
    updateAppearance();
    updateLabel(Left);
    updateLabel(Right);
    showEditors();
    gtk_window_present(GTK_WINDOW(window_));
}

MainWindow::~MainWindow() {
    if (recolorTimer_ != 0) {
        g_source_remove(recolorTimer_);
    }
}

void MainWindow::addActions(GtkApplication* const application) {
    addAction("toggle", [](MainWindow& w) { w.showingDiff_ ? w.showEditors() : w.showDiff(); });
    addAction("edit", [](MainWindow& w) { w.showEditors(); });
    addAction("previous", [](MainWindow& w) { w.view_.goToBlock(w.view_.viewer().currentBlock() - 1); });
    addAction("next", [](MainWindow& w) { w.view_.goToBlock(w.view_.viewer().currentBlock() + 1); });
    addAction("swap", [](MainWindow& w) { w.swapSides(); });
    addAction("copy-diff", [](MainWindow& w) { w.copyDiff(); });
    addAction("open-left", [](MainWindow& w) { w.chooseFile(Left); });
    addAction("open-right", [](MainWindow& w) { w.chooseFile(Right); });
    addAction("font", [](MainWindow& w) { w.chooseFont(); });
    addToggle("ignore-whitespace", &Options::ignoreWhitespace);
    addToggle("ignore-case", &Options::ignoreCase);

    GSimpleAction* const view =
        g_simple_action_new_stateful("view", G_VARIANT_TYPE_STRING, g_variant_new_string("side-by-side"));
    connect(
        view, "change-state",
        +[](GSimpleAction* const action, GVariant* const state, const gpointer window) {
            static_cast<MainWindow*>(window)->onViewChanged(action, state);
        },
        this);
    g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(view));
    g_object_unref(view);

    struct Shortcut {
        const char* action;
        const char* key;
    };

    constexpr Shortcut kShortcuts[] = {
        {"win.toggle", "F5"},
        {"win.edit", "Escape"},
        {"win.previous", "F7"},
        {"win.next", "F8"},
        {"win.open-left", "<Control>1"},
        {"win.open-right", "<Control>2"},
        {"window.close", "<Control>w"},
    };
    for (const Shortcut& shortcut : kShortcuts) {
        const char* const keys[] = {shortcut.key, nullptr};
        gtk_application_set_accels_for_action(application, shortcut.action, keys);
    }
}

void MainWindow::addAction(const char* const name, const Handler handler) {
    GSimpleAction* const action = g_simple_action_new(name, nullptr);
    g_object_set_data(G_OBJECT(action), "window", this);
    connect(
        action, "activate",
        +[](GSimpleAction* const source, GVariant*, const gpointer data) {
            reinterpret_cast<Handler>(data)(*static_cast<MainWindow*>(g_object_get_data(G_OBJECT(source), "window")));
        },
        reinterpret_cast<gpointer>(handler));
    g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(action));
    g_object_unref(action);
}

// An action that turns one comparison option on and off.
void MainWindow::addToggle(const char* const name, bool Options::* const option) {
    struct Target {
        MainWindow* window;
        bool Options::* option;
    };

    GSimpleAction* const action = g_simple_action_new_stateful(name, nullptr, g_variant_new_boolean(FALSE));
    g_signal_connect_data(
        action, "change-state",
        reinterpret_cast<GCallback>(+[](GSimpleAction* const source, GVariant* const state, const gpointer data) {
            const Target& target = *static_cast<const Target*>(data);
            g_simple_action_set_state(source, state);
            target.window->options_.*target.option = g_variant_get_boolean(state) != FALSE;
            target.window->refreshDiff();
        }),
        new Target{this, option}, [](const gpointer data, GClosure*) { delete static_cast<Target*>(data); },
        G_CONNECT_DEFAULT);
    g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(action));
    g_object_unref(action);
}

void MainWindow::setEnabled(const char* const name, const bool enabled) {
    GAction* const action = g_action_map_lookup_action(G_ACTION_MAP(window_), name);
    g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled ? TRUE : FALSE);
}

GtkWidget* MainWindow::createHeader() {
    GtkWidget* const header = gtk_header_bar_new();
    GtkHeaderBar* const bar = GTK_HEADER_BAR(header);
    toggle_                 = newButton(kCompare, "win.toggle");
    gtk_header_bar_pack_start(bar, toggle_);
    gtk_header_bar_pack_start(
        bar, newGroup(newViewButton("_Side by side", "side-by-side"), newViewButton("_Inline", "inline")));

    GtkWidget* const previous = gtk_button_new_from_icon_name("go-up-symbolic");
    gtk_widget_set_tooltip_text(previous, "Previous difference (F7)");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(previous), "win.previous");
    GtkWidget* const next = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_set_tooltip_text(next, "Next difference (F8)");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(next), "win.next");
    gtk_header_bar_pack_end(bar, newButton("Copy _diff", "win.copy-diff"));
    gtk_header_bar_pack_end(bar, newButton("S_wap", "win.swap"));
    gtk_header_bar_pack_end(bar, newGroup(previous, next));
    GtkWidget* const font = newButton("Aa", "win.font");
    gtk_widget_set_tooltip_text(font, "Choose the font");
    gtk_header_bar_pack_end(bar, font);
    return header;
}

GtkWidget* MainWindow::createFileRow() {
    GtkWidget* const row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
    setMargins(row, 8, 6);
    for (const Side side : {Left, Right}) {
        GtkWidget* const half  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* const label = gtk_label_new(nullptr);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_widget_set_hexpand(label, TRUE);
        panes_[side].label = label;
        gtk_box_append(
            GTK_BOX(half), side == Left ? newButton("_Open…", "win.open-left") : newButton("Open…", "win.open-right"));
        gtk_box_append(GTK_BOX(half), label);
        gtk_box_append(GTK_BOX(row), half);
    }
    return row;
}

GtkWidget* MainWindow::createEditors() {
    GtkWidget* const editors = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_set_homogeneous(GTK_BOX(editors), TRUE);
    for (const Side side : {Left, Right}) {
        panes_[side].editor.onEdited = [this, side] { onEdited(side); };
        gtk_box_append(GTK_BOX(editors), panes_[side].editor.widget());
    }
    return editors;
}

void MainWindow::onViewChanged(GSimpleAction* const action, GVariant* const state) {
    g_simple_action_set_state(action, state);
    view_.setInline(std::string_view(g_variant_get_string(state, nullptr)) == "inline");
}

bool MainWindow::onDrop(const GValue* const value, const double x) {
    std::vector<GFile*> files;
    GSList* const list = gdk_file_list_get_files(static_cast<GdkFileList*>(g_value_get_boxed(value)));
    for (const GSList* item = list; item != nullptr; item = item->next) {
        files.push_back(static_cast<GFile*>(item->data));
    }
    g_slist_free(list);
    openFiles(files, x >= gtk_widget_get_width(window_) / 2.0 ? Right : Left);
    return !files.empty();
}

void MainWindow::openFiles(const std::vector<GFile*>& files, const Side single) {
    if (files.size() >= 2) {
        if (loadFile(Left, files[0]) && loadFile(Right, files[1])) {
            showDiff();
        }
    } else if (files.size() == 1 && loadFile(single, files[0])) {
        refreshDiff();
    }
}

void MainWindow::onEdited(const Side side) {
    panes_[side].recolored = false;
    if (recolorTimer_ != 0) { // start again with every key, so typing stays fast
        g_source_remove(recolorTimer_);
    }
    recolorTimer_ = g_timeout_add(
        kRecolorDelay,
        [](const gpointer window) -> gboolean {
            static_cast<MainWindow*>(window)->recolorTimer_ = 0;
            static_cast<MainWindow*>(window)->recolorEditors();
            return G_SOURCE_REMOVE;
        },
        this);
    if (documents_.hasFile(side) && documents_.edited(side, panes_[side].editor.isEmpty())) {
        updateLabel(side);
    }
}

void MainWindow::showDiff() {
    Comparison comparison(panes_[Left].editor.text(), panes_[Right].editor.text(), options_);
    showingDiff_              = true;
    const bool hasDifferences = !comparison.blocks().empty();
    gtk_stack_set_visible_child_name(GTK_STACK(stack_), "diff");
    view_.setComparison(std::move(comparison));
    applyLanguages();
    view_.focus();
    gtk_button_set_label(GTK_BUTTON(toggle_), kEdit);
    setEnabled("edit", true);
    for (const char* const name : {"previous", "next", "copy-diff"}) {
        setEnabled(name, hasDifferences);
    }
}

void MainWindow::showEditors() {
    showingDiff_ = false;
    gtk_stack_set_visible_child_name(GTK_STACK(stack_), "editors");
    panes_[Left].editor.focus();
    gtk_button_set_label(GTK_BUTTON(toggle_), kCompare);
    for (const char* const name : {"edit", "previous", "next", "copy-diff"}) {
        setEnabled(name, false);
    }
    recolorEditors();
}

void MainWindow::refreshDiff() {
    if (showingDiff_) {
        showDiff();
    }
}

void MainWindow::setEditorText(const Side side, const std::u16string& text) {
    panes_[side].editor.setText(text);
    panes_[side].recolored = false;
}

// Colours the panes for their current text and language.
void MainWindow::recolorEditors() {
    if (showingDiff_) {
        return; // showEditors does this later
    }
    for (const Side side : {Left, Right}) {
        if (!panes_[side].recolored) {
            editorColors_.setText(side, panes_[side].editor.text());
            panes_[side].recolored = true;
        }
    }
    editorColors_.update(documents_);
    for (const Side side : {Left, Right}) {
        panes_[side].editor.setColors(editorColors_, side);
    }
    updateStatus();
}

bool MainWindow::loadFile(const Side side, GFile* const file) {
    const UniqueString path(g_file_get_path(file));
    const UniqueString name(g_file_get_parse_name(file));
    std::string error = "It is not on this computer.";
    std::optional<LoadedText> text;
    if (path) {
        text = loadTextFile(path.get(), error);
    }
    if (!text) {
        const UniqueObject<GtkAlertDialog> dialog(gtk_alert_dialog_new("Could not open this file"));
        gtk_alert_dialog_set_detail(dialog.get(), (std::string(name.get()) + "\n\n" + error).c_str());
        gtk_alert_dialog_show(dialog.get(), GTK_WINDOW(window_));
        return false;
    }
    setEditorText(side, text->text);
    documents_.loaded(side, fromUtf8(name.get()).value_or(u"file"), std::move(text->description));
    updateLabel(side);
    recolorEditors();
    return true;
}

void MainWindow::chooseFile(const Side side) {
    const UniqueObject<GtkFileDialog> dialog(gtk_file_dialog_new());
    gtk_file_dialog_set_title(dialog.get(), side == Left ? "Open the original file" : "Open the changed file");
    gtk_file_dialog_open(
        dialog.get(), GTK_WINDOW(window_), nullptr,
        [](GObject* const source, GAsyncResult* const result, const gpointer data) {
            const std::unique_ptr<FileRequest> request(static_cast<FileRequest*>(data));
            const UniqueObject<GFile> file(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, nullptr));
            if (file) { // otherwise the user cancelled
                request->window->openFiles({file.get()}, request->side);
            }
        },
        new FileRequest{this, side});
}

void MainWindow::onLanguageChosen(const int choice) {
    documents_.chooseLanguage(choice);
    if (showingDiff_) {
        applyLanguages();
        updateStatus();
    } else {
        recolorEditors();
    }
    focusContent();
}

void MainWindow::focusContent() {
    if (showingDiff_) {
        view_.focus();
    } else {
        panes_[Left].editor.focus();
    }
}

void MainWindow::chooseFont() {
    const UniqueObject<GtkFontDialog> dialog(gtk_font_dialog_new());
    gtk_font_dialog_set_title(dialog.get(), "Choose a font");
    // Columns only line up in fixed-width fonts.
    const UniqueObject<GtkCustomFilter> filter(gtk_custom_filter_new(
        [](const gpointer item, gpointer) -> gboolean {
            PangoFontFamily* const family =
                g_type_check_instance_is_a(static_cast<GTypeInstance*>(item), PANGO_TYPE_FONT_FACE)
                    ? pango_font_face_get_family(PANGO_FONT_FACE(item))
                    : PANGO_FONT_FAMILY(item);
            return pango_font_family_is_monospace(family);
        },
        nullptr, nullptr));
    gtk_font_dialog_set_filter(dialog.get(), GTK_FILTER(filter.get()));
    const UniqueFont initial(appearance_.font() ? pango_font_description_copy(appearance_.font())
                                                : pango_font_description_from_string("Monospace 11"));
    gtk_font_dialog_choose_font(
        dialog.get(), GTK_WINDOW(window_), initial.get(), nullptr,
        [](GObject* const source, GAsyncResult* const result, const gpointer window) {
            UniqueFont font(gtk_font_dialog_choose_font_finish(GTK_FONT_DIALOG(source), result, nullptr));
            if (font) { // otherwise the user cancelled
                static_cast<MainWindow*>(window)->appearance_.setFont(std::move(font));
            }
        },
        this);
}

void MainWindow::updateAppearance() {
    for (Pane& pane : panes_) {
        pane.editor.setTheme(appearance_.theme());
        pane.editor.setFont(appearance_.font());
    }
    view_.setTheme(appearance_.theme());
}

void MainWindow::applyLanguages() {
    const Comparison& comparison = view_.viewer().comparison();
    view_.setLanguages(documents_.languages(comparison.text(Left), comparison.text(Right)));
}

void MainWindow::swapSides() {
    panes_[Left].editor.swapTexts(panes_[Right].editor);
    panes_[Left].recolored = panes_[Right].recolored = false;
    documents_.swapSides();
    updateLabel(Left);
    updateLabel(Right);
    recolorEditors();
    refreshDiff();
}

void MainWindow::copyDiff() {
    const std::u16string diff = documents_.unifiedDiff(view_.viewer().comparison());
    gdk_clipboard_set_text(gtk_widget_get_clipboard(window_), toUtf8(withLineBreaks(diff, LineBreak::Lf)).c_str());
    gtk_label_set_text(GTK_LABEL(status_), toUtf8(kCopiedStatus).c_str());
}

void MainWindow::updateLabel(const Side side) const {
    gtk_label_set_text(GTK_LABEL(panes_[side].label), toUtf8(documents_.label(side)).c_str());
}

void MainWindow::updateStatus() const {
    const Comparison& comparison = view_.viewer().comparison();
    const auto language          = [&](const auto& texts) {
        return documents_.foundLanguage(texts.text(Left), texts.text(Right));
    };
    const std::u16string text =
        showingDiff_ ? comparisonStatus(comparison, view_.viewer().currentBlock(), options_, language(comparison))
                     : editingStatus(language(editorColors_));
    gtk_label_set_text(GTK_LABEL(status_), toUtf8(text).c_str());
}
