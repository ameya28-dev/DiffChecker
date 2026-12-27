#include <windows.h>

#include "main_window.hpp"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    MainWindow window;
    if (!window.create(instance, showCommand)) return 1;
    window.openFromCommandLine();
    return window.run();
}
