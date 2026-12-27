#include "platform/linux/diff_view.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "core/text_decoding.hpp"
#include "core/unicode.hpp"

namespace {

    constexpr int kWheelRows = 3, kWheelColumns = 6; // for one click of a mouse wheel

    // A widget that lets a DiffView draw itself.
    struct DiffArea {
        GtkWidget parent;
        DiffView* view;
    };

    DiffView* viewOf(GtkWidget* const widget) {
        return reinterpret_cast<DiffArea*>(widget)->view;
    }

    void initAreaClass(const gpointer areaClass, gpointer) {
        auto* const widgetClass    = static_cast<GtkWidgetClass*>(areaClass);
        widgetClass->size_allocate = [](GtkWidget* const widget, const int width, const int height, int) {
            viewOf(widget)->resized(width, height);
        };
        widgetClass->snapshot = [](GtkWidget* const widget, GtkSnapshot* const snapshot) {
            viewOf(widget)->draw(snapshot);
        };
    }

    GtkWidget* newArea(DiffView* const view) {
        static const GType type = g_type_register_static_simple(GTK_TYPE_WIDGET, "DiffCheckerArea",
            sizeof(GtkWidgetClass), initAreaClass, sizeof(DiffArea), nullptr, G_TYPE_FLAG_NONE);
        auto* const area        = static_cast<DiffArea*>(g_object_new(type, nullptr));
        area->view              = view;
        return &area->parent;
    }

    graphene_rect_t toGraphene(const Rect& r) {
        return GRAPHENE_RECT_INIT(static_cast<float>(r.left), static_cast<float>(r.top),
            static_cast<float>(std::max(0, r.right - r.left)), static_cast<float>(std::max(0, r.bottom - r.top)));
    }

    GdkRGBA toRgba(const Color color) {
        return {static_cast<float>(color.red) / 255.0F, static_cast<float>(color.green) / 255.0F,
            static_cast<float>(color.blue) / 255.0F, 1.0F};
    }

    // Draws with GTK's renderer, which uses the GPU when there is one.
    class SnapshotCanvas final : public Canvas {
    public:
        // `baseline` is how far below the top of a row its text stands, whatever fonts the text needs.
        SnapshotCanvas(GtkSnapshot* const snapshot, PangoLayout* const layout, const int baseline)
            : snapshot_(snapshot), layout_(layout), baseline_(baseline) {}

        void fill(const Rect& area, const Color color) override {
            const graphene_rect_t bounds = toGraphene(area);
            const GdkRGBA rgba           = toRgba(color);
            gtk_snapshot_append_color(snapshot_, &rgba, &bounds);
        }

        void text(const int x, const int y, const std::u16string_view s, const Color color, const Rect& clip) override {
            setText(s);
            const graphene_rect_t bounds  = toGraphene(clip);
            const graphene_point_t origin = GRAPHENE_POINT_INIT(static_cast<float>(x),
                static_cast<float>(y + baseline_ - PANGO_PIXELS(pango_layout_get_baseline(layout_))));
            const GdkRGBA rgba            = toRgba(color);
            gtk_snapshot_push_clip(snapshot_, &bounds);
            gtk_snapshot_save(snapshot_);
            gtk_snapshot_translate(snapshot_, &origin);
            gtk_snapshot_append_layout(snapshot_, layout_, &rgba);
            gtk_snapshot_restore(snapshot_);
            gtk_snapshot_pop(snapshot_);
        }

        void measure(const std::u16string_view s, std::vector<int>& extents) override {
            setText(s);
            PangoLayoutLine* const line = pango_layout_get_line_readonly(layout_, 0);
            int byte                    = 0; // where the current character starts in the UTF-8 text
            for (size_t i = 0; i < s.size();) {
                const size_t units = isHighSurrogate(s[i]) && i + 1 < s.size() && isLowSurrogate(s[i + 1]) ? 2 : 1;
                int position       = 0;
                pango_layout_line_index_to_x(line, byte, TRUE, &position);
                std::fill_n(extents.begin() + static_cast<std::ptrdiff_t>(i), units, PANGO_PIXELS(position));
                byte += units == 2 ? 4 : s[i] < 0x80 ? 1 : s[i] < 0x800 ? 2 : 3;
                i += units;
            }
        }

    private:
        void setText(const std::u16string_view s) {
            const std::string utf8 = toUtf8(s);
            pango_layout_set_text(layout_, utf8.data(), static_cast<int>(utf8.size()));
        }

        GtkSnapshot* snapshot_;
        PangoLayout* layout_;
        int baseline_;
    };

    std::optional<Scroll> scrollForKey(const guint key, const bool control) {
        switch (key) {
        case GDK_KEY_Up:
        case GDK_KEY_KP_Up:
            return Scroll::LineUp;
        case GDK_KEY_Down:
        case GDK_KEY_KP_Down:
            return Scroll::LineDown;
        case GDK_KEY_Left:
        case GDK_KEY_KP_Left:
            return Scroll::ColumnsLeft;
        case GDK_KEY_Right:
        case GDK_KEY_KP_Right:
            return Scroll::ColumnsRight;
        case GDK_KEY_Page_Up:
        case GDK_KEY_KP_Page_Up:
            return Scroll::PageUp;
        case GDK_KEY_Page_Down:
        case GDK_KEY_KP_Page_Down:
        case GDK_KEY_space:
            return Scroll::PageDown;
        case GDK_KEY_Home:
        case GDK_KEY_KP_Home:
            return control ? Scroll::Top : Scroll::LineStart;
        case GDK_KEY_End:
        case GDK_KEY_KP_End:
            return control ? Scroll::Bottom : Scroll::LineEnd;
        default:
            return std::nullopt;
        }
    }

    // Takes the whole steps out of an amount and leaves the rest for next time.
    int takeSteps(double& amount) {
        const double whole = std::trunc(amount);
        amount -= whole;
        return static_cast<int>(whole);
    }

} // namespace

DiffView::DiffView() : grid_(gtk_grid_new()), area_(newArea(this)) {
    vertical_   = gtk_adjustment_new(0, 0, 0, 0, 0, 0);
    horizontal_ = gtk_adjustment_new(0, 0, 0, 0, 0, 0);
    gtk_widget_add_css_class(area_, "monospace");
    gtk_widget_set_focusable(area_, TRUE);
    gtk_widget_set_overflow(area_, GTK_OVERFLOW_HIDDEN);
    gtk_widget_set_hexpand(area_, TRUE);
    gtk_widget_set_vexpand(area_, TRUE);
    gtk_grid_attach(GTK_GRID(grid_), area_, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid_), gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, vertical_), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid_), gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL, horizontal_), 0, 1, 1, 1);

    for (GtkAdjustment* const adjustment : {vertical_, horizontal_}) {
        connect(
            adjustment, "value-changed",
            +[](GtkAdjustment*, const gpointer view) { static_cast<DiffView*>(view)->onScrollBar(); }, this);
    }

    GtkEventController* const wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    connect(
        wheel, "scroll",
        +[](GtkEventControllerScroll* const controller, const double x, const double y,
             const gpointer view) -> gboolean {
            static_cast<DiffView*>(view)->onWheel(controller, x, y);
            return GDK_EVENT_STOP;
        },
        this);
    gtk_widget_add_controller(area_, wheel);

    GtkEventController* const keys = gtk_event_controller_key_new();
    connect(
        keys, "key-pressed",
        +[](GtkEventControllerKey*, const guint key, guint, const GdkModifierType modifiers, const gpointer view)
            -> gboolean { return static_cast<DiffView*>(view)->onKey(key, modifiers) ? TRUE : FALSE; },
        this);
    gtk_widget_add_controller(area_, keys);

    GtkGesture* const drag = gtk_gesture_drag_new();
    connect(
        drag, "drag-begin",
        +[](GtkGestureDrag*, const double x, const double y, const gpointer data) {
            auto* const view = static_cast<DiffView*>(data);
            view->focus();
            view->dragStart_ = view->viewer_.isInStrip(static_cast<int>(x)) ? y : -1;
            if (view->dragStart_ >= 0) {
                view->viewer_.dragStrip(static_cast<int>(y));
                view->refresh();
            }
        },
        this);
    connect(
        drag, "drag-update",
        +[](GtkGestureDrag*, double, const double y, const gpointer data) {
            auto* const view = static_cast<DiffView*>(data);
            if (view->dragStart_ >= 0) {
                view->viewer_.dragStrip(static_cast<int>(view->dragStart_ + y));
                view->refresh();
            }
        },
        this);
    gtk_widget_add_controller(area_, GTK_EVENT_CONTROLLER(drag));
}

void DiffView::setComparison(Comparison comparison) {
    viewer_.setComparison(std::move(comparison));
    blockChanged();
}

void DiffView::setLanguages(const std::array<const Language*, 2>& languages) {
    viewer_.setLanguages(languages);
    refresh();
}

void DiffView::setInline(const bool on) {
    if (on == viewer_.isInline()) {
        return;
    }
    viewer_.setInline(on);
    blockChanged();
}

void DiffView::goToBlock(const int index) {
    viewer_.goToBlock(index);
    blockChanged();
}

void DiffView::focus() {
    gtk_widget_grab_focus(area_);
}

void DiffView::resized(const int width, const int height) {
    updateFont();
    viewer_.setSize(width, height);
    refresh();
}

void DiffView::draw(GtkSnapshot* const snapshot) {
    if (updateFont()) { // the scroll bars must not change while drawing
        g_idle_add_once([](const gpointer view) { static_cast<DiffView*>(view)->refresh(); }, this);
    }
    SnapshotCanvas canvas(snapshot, layout_.get(), baseline_);
    viewer_.paint(canvas);
}

void DiffView::refresh() {
    refreshing_ = true;
    gtk_adjustment_configure(vertical_, viewer_.top(), 0, std::max(viewer_.totalRows(), viewer_.visibleRows()), 1,
        viewer_.visibleRows(), viewer_.visibleRows());
    gtk_adjustment_configure(horizontal_, viewer_.column(), 0,
        std::max(viewer_.totalColumns(), viewer_.visibleColumns()), 4, viewer_.visibleColumns(),
        viewer_.visibleColumns());
    refreshing_ = false;
    gtk_widget_queue_draw(area_);
}

void DiffView::blockChanged() {
    refresh();
    if (onBlockChanged) {
        onBlockChanged();
    }
}

bool DiffView::updateFont() {
    const guint serial = pango_context_get_serial(gtk_widget_get_pango_context(area_));
    if (layout_ && serial == fontSerial_) {
        return false;
    }
    fontSerial_ = serial;

    // Whole-pixel character widths keep the columns and line numbers aligned.
    const UniqueObject<PangoContext> context(gtk_widget_create_pango_context(area_));
    pango_context_set_round_glyph_positions(context.get(), TRUE);
    const cairo_font_options_t* const current = pango_cairo_context_get_font_options(context.get());
    cairo_font_options_t* const options = current ? cairo_font_options_copy(current) : cairo_font_options_create();
    cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_ON);
    pango_cairo_context_set_font_options(context.get(), options);
    cairo_font_options_destroy(options);

    layout_.reset(pango_layout_new(context.get()));
    pango_layout_set_auto_dir(layout_.get(), FALSE);
    pango_layout_set_single_paragraph_mode(layout_.get(), TRUE);
    pango_layout_set_text(layout_.get(), "0", 1);
    int width = 0, height = 0;
    pango_layout_get_pixel_size(layout_.get(), &width, &height);
    baseline_ = PANGO_PIXELS(pango_layout_get_baseline(layout_.get()));
    viewer_.setFont(width, height, 96); // GTK scales everything itself
    columnWidth_ = std::max(1, width);
    rowHeight_   = std::max(1, height);
    return true;
}

void DiffView::onScrollBar() {
    if (refreshing_) {
        return;
    }
    viewer_.scrollTo(static_cast<int>(std::lround(gtk_adjustment_get_value(vertical_))),
        static_cast<int>(std::lround(gtk_adjustment_get_value(horizontal_))));
    gtk_widget_queue_draw(area_);
}

void DiffView::onWheel(GtkEventControllerScroll* const controller, double x, double y) {
    GtkEventController* const base = GTK_EVENT_CONTROLLER(controller);
    if ((gtk_event_controller_get_current_event_state(base) & GDK_SHIFT_MASK) != 0) {
        std::swap(x, y);
    }
    if (gtk_event_controller_scroll_get_unit(controller) == GDK_SCROLL_UNIT_WHEEL) {
        wheelRows_ += y * kWheelRows;
        wheelColumns_ += x * kWheelColumns;
    } else { // a touchpad reports pixels
        wheelRows_ += y / rowHeight_;
        wheelColumns_ += x / columnWidth_;
    }
    const int rows = takeSteps(wheelRows_), columns = takeSteps(wheelColumns_);
    viewer_.scrollBy(rows, columns);
    refresh();
}

bool DiffView::onKey(const guint key, const GdkModifierType modifiers) {
    const auto action = scrollForKey(key, (modifiers & GDK_CONTROL_MASK) != 0);
    if (!action) {
        return false;
    }
    viewer_.scroll(*action);
    refresh();
    return true;
}
