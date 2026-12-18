#include "common.h"
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int);
/* The 32-bit worker needs no runtime initialization or C++ support. */
void __cdecl PinEntry(void) {
    int result = WinMain(GetModuleHandleW(NULL), NULL, NULL, SW_HIDE);
    ExitProcess((UINT)result);
}
