#include "common.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, LPWSTR line, int show) {
    (void)instance; (void)prev; (void)show;
    DWORD pid = (DWORD)wcstoul(line, NULL, 10);
    if (!pid) return 1;
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
    wchar_t name[128];
    EventName(name, L"Stop", pid);
    HANDLE stop = OpenEventW(SYNCHRONIZE, FALSE, name);
    EventName(name, L"Ready", pid);
    HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (!parent || !stop || !ready) return 2;
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) return 3;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash) return 3;
    wcscpy(slash + 1, L"pin32.dll");
    HMODULE dll = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) return 4;
    INSTALL_HOOKS install = (INSTALL_HOOKS)GetProcAddress(dll, "InstallHooks");
    REMOVE_HOOKS remove = (REMOVE_HOOKS)GetProcAddress(dll, "RemoveHooks");
    if (!install || !remove || !install()) return 5;
    SetEvent(ready);
    CloseHandle(ready);
    HANDLE handles[] = {stop, parent};
    MSG msg;
    BOOL quit = FALSE;
    while (!quit) {
        DWORD result = MsgWaitForMultipleObjects(2, handles, FALSE, INFINITE, QS_ALLINPUT);
        if (result != WAIT_OBJECT_0 + 2) break;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { quit = TRUE; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    remove();
    FreeLibrary(dll);
    CloseHandle(stop);
    CloseHandle(parent);
    return 0;
}
