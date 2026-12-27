#ifndef DIFFCHECKER_PLATFORM_LINUX_DIFF_VIEW_HPP
#define DIFFCHECKER_PLATFORM_LINUX_DIFF_VIEW_HPP

#include <array>
#include <functional>
#include <gtk/gtk.h>

#include "app/diff_viewer.hpp"
#include "platform/linux/gtk_util.hpp"

// Widgets around a DiffViewer: the area it draws in, scroll bars, and input.
class DiffView {
public:
    DiffView();
    DiffView(const DiffView&)            = delete;
    DiffView& operator=(const DiffView&) = delete;
    ~DiffView()                          = default;

    // Belongs to the parent it is added to.
    GtkWidget* widget() const {
        return grid_;
    }

    const DiffViewer& viewer() const {
        return viewer_;
    }

    void setComparison(Comparison comparison);
    void setLanguages(const std::array<const Language*, 2>& languages);
    void setTheme(const Theme& theme);
    void setInline(bool on);
    void goToBlock(int index);
    void focus();

    std::function<void()> onBlockChanged;

    // Called by the drawing area.
    void resized(int width, int height);
    void draw(GtkSnapshot* snapshot);

private:
    void refresh(); // after anything in the viewer changes
    void blockChanged();
    bool updateFont(); // returns whether the font changed
    void onScrollBar();
    void onWheel(GtkEventControllerScroll* controller, double x, double y);
    bool onKey(guint key, GdkModifierType modifiers);

    DiffViewer viewer_;
    GtkWidget* grid_           = nullptr;
    GtkWidget* area_           = nullptr;
    GtkAdjustment* vertical_   = nullptr;
    GtkAdjustment* horizontal_ = nullptr;
    UniqueObject<PangoLayout> layout_; // reused for every piece of text
    guint fontSerial_ = 0;
    int rowHeight_ = 1, columnWidth_ = 1, baseline_ = 0;
    double wheelRows_ = 0, wheelColumns_ = 0; // scrolled so far, but less than a whole row or column
    double dragStart_ = -1; // y where a drag in the strip began, or -1
    bool refreshing_  = false; // true while the program, not the user, moves the scroll bars
};

#endif // DIFFCHECKER_PLATFORM_LINUX_DIFF_VIEW_HPP
