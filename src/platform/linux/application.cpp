#include "platform/linux/application.hpp"

#include <gtk/gtk.h>
#include <memory>
#include <vector>

#include "platform/linux/gtk_util.hpp"
#include "platform/linux/main_window.hpp"

namespace {

    using WindowPointer = std::unique_ptr<MainWindow>;

    void onActivate(GtkApplication* const application, const gpointer window) {
        *static_cast<WindowPointer*>(window) = std::make_unique<MainWindow>(application);
    }

    void onOpen(
        GtkApplication* const application, GFile** const files, const int count, const char*, const gpointer window) {
        onActivate(application, window);
        (*static_cast<WindowPointer*>(window))->openFiles(std::vector<GFile*>(files, files + count));
    }

} // namespace

int runApplication(const int argc, char** const argv) {
    WindowPointer window;
    // Every start is its own window, as on Windows, and can read pipes that belong to its own process.
    const UniqueObject<GtkApplication> application(gtk_application_new(
        "local.DiffChecker", static_cast<GApplicationFlags>(G_APPLICATION_HANDLES_OPEN | G_APPLICATION_NON_UNIQUE)));
    connect(application.get(), "activate", onActivate, &window);
    connect(application.get(), "open", onOpen, &window);
    return g_application_run(G_APPLICATION(application.get()), argc, argv);
}
