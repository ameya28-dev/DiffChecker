#include "platform/linux/choice_button.hpp"

#include "platform/linux/gtk_util.hpp"

GtkWidget* ChoiceButton::create(GtkWindow* const window, const std::vector<std::string>& choices) {
    window_  = window;
    choices_ = choices;
    list_    = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list_), GTK_SELECTION_BROWSE);
    for (const std::string& choice : choices_) {
        GtkWidget* const label = gtk_label_new(choice.c_str());
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_list_box_append(GTK_LIST_BOX(list_), label);
    }
    connect(
        list_, "row-activated",
        +[](GtkListBox*, GtkListBoxRow* const row, const gpointer self) {
            static_cast<ChoiceButton*>(self)->choose(gtk_list_box_row_get_index(row));
        },
        this);

    GtkWidget* const scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroller), 400);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list_);

    popover_ = gtk_popover_new();
    gtk_popover_set_autohide(GTK_POPOVER(popover_), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(popover_), FALSE);
    gtk_popover_set_child(GTK_POPOVER(popover_), scroller);
    connect(
        popover_, "map",
        +[](GtkWidget*, const gpointer self) {
            GtkListBox* const list = GTK_LIST_BOX(static_cast<ChoiceButton*>(self)->list_);
            gtk_widget_grab_focus(GTK_WIDGET(gtk_list_box_get_selected_row(list)));
        },
        this);

    button_ = gtk_menu_button_new();
    gtk_menu_button_set_direction(GTK_MENU_BUTTON(button_), GTK_ARROW_UP);
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(button_), TRUE);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(button_), popover_);

    // Without a grab, closing the list is up to us: for Escape, a click elsewhere, or another window.
    GtkEventController* const keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    connect(
        keys, "key-pressed",
        +[](GtkEventControllerKey*, const guint key, guint, GdkModifierType, const gpointer self) -> gboolean {
            const auto* const button = static_cast<ChoiceButton*>(self);
            if (key != GDK_KEY_Escape || !gtk_widget_get_visible(button->popover_)) {
                return FALSE;
            }
            button->close();
            return TRUE;
        },
        this);
    gtk_widget_add_controller(GTK_WIDGET(window), keys);
    GtkGesture* const click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0); // any button
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    connect(
        click, "pressed",
        +[](GtkGestureClick*, int, const double x, const double y, const gpointer self) {
            static_cast<ChoiceButton*>(self)->closeIfOutside(x, y);
        },
        this);
    gtk_widget_add_controller(GTK_WIDGET(window), GTK_EVENT_CONTROLLER(click));
    connect(
        window, "notify::is-active",
        +[](GtkWindow* const source, GParamSpec*, const gpointer self) {
            if (!gtk_window_is_active(source)) {
                static_cast<ChoiceButton*>(self)->close();
            }
        },
        this);

    select(0);
    return button_;
}

void ChoiceButton::select(const int index) {
    gtk_list_box_select_row(GTK_LIST_BOX(list_), gtk_list_box_get_row_at_index(GTK_LIST_BOX(list_), index));
    gtk_menu_button_set_label(GTK_MENU_BUTTON(button_), choices_[static_cast<size_t>(index)].c_str());
}

void ChoiceButton::choose(const int index) {
    gtk_menu_button_set_label(GTK_MENU_BUTTON(button_), choices_[static_cast<size_t>(index)].c_str());
    close();
    if (onChosen) {
        onChosen(index);
    }
}

void ChoiceButton::close() const {
    gtk_popover_popdown(GTK_POPOVER(popover_));
}

void ChoiceButton::closeIfOutside(const double x, const double y) const {
    GtkWidget* const target = gtk_widget_pick(GTK_WIDGET(window_), x, y, GTK_PICK_DEFAULT);
    // The button closes its own list.
    if (gtk_widget_get_visible(popover_) && (!target || !gtk_widget_is_ancestor(target, button_))) {
        close();
    }
}
