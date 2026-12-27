#include "platform/win32/main_window.hpp"
#include "platform/win32/windows_api.hpp"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    MainWindow window;
    if (!window.create(instance, showCommand)) {
        return 1;
    }
    window.openFromCommandLine();
    return window.run();
}
