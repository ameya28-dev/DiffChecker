#ifndef DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP
#define DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP

#include <array>
#include <gtk/gtk.h>
#include <string>
#include <vector>

#include "app/documents.hpp"
#include "app/editor_colors.hpp"
#include "platform/linux/appearance.hpp"
#include "platform/linux/choice_button.hpp"
#include "platform/linux/diff_view.hpp"
#include "platform/linux/text_editor.hpp"

// The application window: a header bar, two text panes to edit, and the diff view.
class MainWindow {
public:
    explicit MainWindow(GtkApplication* application);
    MainWindow(const MainWindow&)            = delete;
    MainWindow& operator=(const MainWindow&) = delete;
    ~MainWindow();

    // One file goes to `single`. Two files are compared right away.
    void openFiles(const std::vector<GFile*>& files, Side single = Left);

private:
    struct Pane {
        TextEditor editor;
        GtkWidget* label = nullptr;
        bool recolored   = false; // whether the colours are for the current text
    };

    using Handler = void (*)(MainWindow&);

    void addActions(GtkApplication* application);
    void addAction(const char* name, Handler handler);
    void addToggle(const char* name, bool Options::* option);
    void setEnabled(const char* name, bool enabled);
    GtkWidget* createHeader();
    GtkWidget* createFileRow();
    GtkWidget* createEditors();

    void onViewChanged(GSimpleAction* action, GVariant* state);
    bool onDrop(const GValue* value, double x);
    void onEdited(Side side);

    void showDiff();
    void showEditors();
    void refreshDiff(); // compares again if the diff is showing
    void setEditorText(Side side, const std::u16string& text);
    void recolorEditors();
    bool loadFile(Side side, GFile* file);
    void chooseFile(Side side);
    void onLanguageChosen(int choice);
    void focusContent();
    void chooseFont();
    void updateAppearance();
    void applyLanguages(); // to the diff
    void swapSides();
    void copyDiff();

    void updateLabel(Side side) const;
    void updateStatus() const;

    GtkWidget* window_ = nullptr;
    GtkWidget* toggle_ = nullptr;
    GtkWidget* stack_  = nullptr;
    GtkWidget* status_ = nullptr;
    std::array<Pane, 2> panes_;
    Appearance appearance_;
    ChoiceButton language_, theme_;
    Documents documents_;
    EditorColors editorColors_;
    guint recolorTimer_ = 0;
    DiffView view_;
    Options options_;
    bool showingDiff_ = false;
};

#endif // DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP
