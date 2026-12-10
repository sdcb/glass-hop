#include "app/gh_app.h"

#include <shellapi.h>
#include <stdlib.h>
#include <string.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        if (argc >= 4 && wcscmp(argv[1], L"--screenshot") == 0) {
            UINT w = 1440;
            UINT h = 920;
            if (argc >= 6) {
                w = (UINT)_wtoi(argv[4]);
                h = (UINT)_wtoi(argv[5]);
                if (w < 640) w = 640;
                if (h < 480) h = 480;
            }
            int rc = gh_app_render_screenshot(argv[2], argv[3], w, h);
            LocalFree(argv);
            return rc;
        }
        LocalFree(argv);
    }

    return gh_app_run(hInstance, nCmdShow);
}
