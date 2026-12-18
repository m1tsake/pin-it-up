#include "common.h"
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int);
/* Both GCC and TinyCC supply the small, standard WinMain CRT entry point. */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR ignored, int show) {
    (void)ignored;
    int count = 0;
    LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &count);
    int result = wWinMain(instance, previous, count > 1 ? args[1] : L"", show);
    if (args) LocalFree(args);
    return result;
}
