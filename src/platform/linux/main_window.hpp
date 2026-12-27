#ifndef DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP
#define DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP

#include <array>
#include <gtk/gtk.h>
#include <string>
#include <vector>

#include "app/documents.hpp"
#include "platform/linux/diff_view.hpp"

// The application window: a header bar, two text panes to edit, and the diff view.
class MainWindow {
public:
    explicit MainWindow(GtkApplication* application);
    MainWindow(const MainWindow&)            = delete;
    MainWindow& operator=(const MainWindow&) = delete;
    ~MainWindow()                            = default;

    // One file goes to `single`. Two files are compared right away.
    void openFiles(const std::vector<GFile*>& files, Side single = Left);

private:
    struct Pane {
        GtkWidget* editor     = nullptr;
        GtkTextBuffer* buffer = nullptr;
        GtkWidget* label      = nullptr;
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
    void onEdited(const GtkTextBuffer* buffer);

    void showDiff();
    void showEditors();
    void refreshDiff(); // compares again if the diff is showing
    std::u16string editorText(Side side) const;
    void setEditorText(Side side, const std::u16string& text);
    bool loadFile(Side side, GFile* file);
    void chooseFile(Side side);
    void swapSides();
    void copyDiff();

    void updateLabel(Side side) const;
    void updateStatus() const;

    GtkWidget* window_ = nullptr;
    GtkWidget* toggle_ = nullptr;
    GtkWidget* stack_  = nullptr;
    GtkWidget* status_ = nullptr;
    std::array<Pane, 2> panes_;
    Documents documents_;
    DiffView view_;
    Options options_;
    bool showingDiff_ = false;
    bool settingText_ = false; // true while the program, not the user, changes a pane
};

#endif // DIFFCHECKER_PLATFORM_LINUX_MAIN_WINDOW_HPP
