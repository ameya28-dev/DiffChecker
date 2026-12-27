#include "platform/win32/main_window.hpp"
#include "platform/win32/windows_api.hpp"

int WINAPI wWinMain(const HINSTANCE hInstance, HINSTANCE, PWSTR, const int nShowCmd) {
    MainWindow window;
    if (!window.create(hInstance, nShowCmd)) {
        return 1;
    }
    window.openFromCommandLine();
    return window.run();
}
