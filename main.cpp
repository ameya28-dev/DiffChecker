#ifdef _WIN32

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

#else

#include "platform/linux/application.hpp"

int main(const int argc, char** const argv) {
    return runApplication(argc, argv);
}

#endif
