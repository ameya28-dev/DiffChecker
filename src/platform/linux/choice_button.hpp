#ifndef DIFFCHECKER_PLATFORM_LINUX_CHOICE_BUTTON_HPP
#define DIFFCHECKER_PLATFORM_LINUX_CHOICE_BUTTON_HPP

#include <functional>
#include <gtk/gtk.h>
#include <string>
#include <vector>

// A button that opens a list to choose from. GtkDropDown does the same, but its list grabs the input when it opens.
// The Windows Subsystem for Linux refuses that, so there the list closes at once. This list does not grab the input.
class ChoiceButton {
public:
    ChoiceButton()                               = default;
    ChoiceButton(const ChoiceButton&)            = delete;
    ChoiceButton& operator=(const ChoiceButton&) = delete;
    ~ChoiceButton()                              = default;

    // The first choice starts out chosen. The widget belongs to the parent it is added to.
    GtkWidget* create(GtkWindow* window, const std::vector<std::string>& choices);

    void select(int index); // does not call onChosen

    std::function<void(int)> onChosen;

private:
    void choose(int index);
    void close() const;
    void closeIfOutside(double x, double y) const; // for a click in the window

    GtkWindow* window_  = nullptr;
    GtkWidget* button_  = nullptr;
    GtkWidget* popover_ = nullptr;
    GtkWidget* list_    = nullptr;
    std::vector<std::string> choices_;
};

#endif // DIFFCHECKER_PLATFORM_LINUX_CHOICE_BUTTON_HPP
