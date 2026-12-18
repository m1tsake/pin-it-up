#include "common.h"
#include <stdio.h>

static FILE *report;
static int failures, checks, customCommands;

static void Check(BOOL pass, const char *name) {
    ++checks;
    if (!pass) ++failures;
    fprintf(report, "%s %s\n", pass ? "PASS" : "FAIL", name);
    fflush(report);
}

static void Pump(DWORD duration) {
    DWORD end = GetTickCount() + duration;
    while ((LONG)(end - GetTickCount()) > 0) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    }
}

static BOOL IsTop(HWND window) {
    return (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

static BOOL Before(HWND first, HWND second) {
    for (HWND window = GetTopWindow(NULL); window; window = GetWindow(window, GW_HWNDNEXT)) {
        if (window == first) return TRUE;
        if (window == second) return FALSE;
    }
    return FALSE;
}

static LRESULT CALLBACK FixtureProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_SYSCOMMAND && wp == PIN_FIRST_ID) { ++customCommands; return 0; }
    return DefWindowProcW(window, message, wp, lp);
}

static UINT OpenSystemMenu(HWND window) {
    HMENU menu = GetSystemMenu(window, FALSE);
    SendMessageW(window, WM_INITMENU, (WPARAM)menu, 0);
    SendMessageW(window, WM_INITMENUPOPUP, (WPARAM)menu, MAKELPARAM(0, TRUE));
    UINT id = 0;
    FindPinItem(menu, &id);
    return id;
}

static void Toggle(HWND window, BOOL posted) {
    UINT id = OpenSystemMenu(window);
    if (posted) PostMessageW(window, WM_SYSCOMMAND, id, 0);
    else SendMessageW(window, WM_SYSCOMMAND, id, 0);
    Pump(250);
}

int RunTests(void) {
#ifdef _WIN64
    report = fopen("integration-x64.txt", "w");
#else
    report = fopen("integration-x86.txt", "w");
#endif
    if (!report) return 99;
    Check(FindWindowW(PIN_CLASS, NULL) != NULL, "tray manager running");
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = FixtureProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"WindowPin.Integration.Fixture";
    RegisterClassW(&wc);
    HWND a = CreateWindowExW(0, wc.lpszClassName, L"Pin Test A", WS_OVERLAPPEDWINDOW,
        10, 10, 320, 180, NULL, NULL, wc.hInstance, NULL);
    HWND b = CreateWindowExW(0, wc.lpszClassName, L"Pin Test B", WS_OVERLAPPEDWINDOW,
        50, 50, 320, 180, NULL, NULL, wc.hInstance, NULL);
    HWND c = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Already topmost", WS_OVERLAPPEDWINDOW,
        90, 90, 320, 180, NULL, NULL, wc.hInstance, NULL);
    HWND d = CreateWindowExW(0, wc.lpszClassName, L"Application changes state", WS_OVERLAPPEDWINDOW,
        130, 130, 320, 180, NULL, NULL, wc.hInstance, NULL);
    Check(a && b && c && d, "four native fixture windows created");
    HMENU menu = GetSystemMenu(a, FALSE);
    AppendMenuW(menu, MF_STRING, PIN_FIRST_ID, L"Existing application command");
    int originalCount = GetMenuItemCount(menu);
    UINT pinId = OpenSystemMenu(a);
    Check(pinId != 0 && pinId != PIN_FIRST_ID, "menu inserted with collision-free ID");
    Check(!IsTop(a) && !IsTop(b) && IsTop(c), "opening menu never changes topmost state");
    Check(GetMenuItemCount(menu) == originalCount + 2, "one command and one separator added");
    OpenSystemMenu(a); OpenSystemMenu(a);
    Check(GetMenuItemCount(menu) == originalCount + 2, "reopening never duplicates item");
    Check(GetMenuState(menu, SC_CLOSE, MF_BYCOMMAND) != (UINT)-1 &&
        GetMenuState(menu, SC_MINIMIZE, MF_BYCOMMAND) != (UINT)-1,
        "original close and minimize commands preserved");
    SendMessageW(a, WM_SYSCOMMAND, PIN_FIRST_ID, 0);
    Check(customCommands == 1 && !IsTop(a), "application's colliding command still works");
    Toggle(a, FALSE);
    Check(IsTop(a), "synchronous system command pins window");
    OpenSystemMenu(a);
    Check((GetMenuState(menu, pinId, MF_BYCOMMAND) & MF_CHECKED) != 0, "pinned menu item checked");
    Toggle(b, TRUE);
    Check(IsTop(a) && IsTop(b), "posted system command pins second window independently");
    SetWindowPos(a, HWND_TOP, 0, 0, 0, 0, PIN_POSITION_FLAGS);
    Check(Before(a, b) && IsTop(a) && IsTop(b), "native order can put A above B");
    SetWindowPos(b, HWND_TOP, 0, 0, 0, 0, PIN_POSITION_FLAGS);
    Check(Before(b, a) && IsTop(a) && IsTop(b), "native order can put B above A");
    SetWindowPos(d, HWND_TOP, 0, 0, 0, 0, PIN_POSITION_FLAGS);
    Check(Before(a, d) && Before(b, d) && !IsTop(d), "normal window stays behind topmost group");
    Toggle(a, TRUE);
    Check(!IsTop(a) && IsTop(b), "second manual click unpins A without changing B");
    OpenSystemMenu(a);
    Check(!(GetMenuState(menu, pinId, MF_BYCOMMAND) & MF_CHECKED), "unpinned menu item unchecked");
    DestroyWindow(b);
    b = CreateWindowExW(0, wc.lpszClassName, L"New B", WS_OVERLAPPEDWINDOW,
        50, 50, 320, 180, NULL, NULL, wc.hInstance, NULL);
    Check(!IsTop(b) && !GetPropW(b, PIN_SESSION_PROP), "new window never inherits previous pin");
    Toggle(a, FALSE);
    Toggle(c, FALSE);
    Check(IsTop(a) && !IsTop(c), "manual changes recorded for originally normal and topmost windows");
    Toggle(d, FALSE);
    SetWindowPos(d, HWND_NOTOPMOST, 0, 0, 0, 0, PIN_POSITION_FLAGS);
    HWND manager = FindWindowW(PIN_CLASS, NULL);
    PostMessageW(manager, WM_CLOSE, 0, 0);
    for (int i = 0; i < 80 && FindWindowW(PIN_CLASS, NULL); ++i) Pump(50);
    Pump(300);
    Check(!FindWindowW(PIN_CLASS, NULL), "tray exit shuts down manager");
    Check(!IsTop(a) && !IsTop(b) && IsTop(c), "exit restores original states, including originally topmost");
    Check(!IsTop(d), "exit respects application's later state change");
    Check(!GetPropW(a, PIN_SESSION_PROP) && !GetPropW(c, PIN_SESSION_PROP), "session markers removed");
    Check(FindPinItem(menu, NULL) < 0 && GetMenuItemCount(menu) == originalCount,
        "exit removes only utility's menu additions");
    Check(GetMenuState(menu, PIN_FIRST_ID, MF_BYCOMMAND) != (UINT)-1, "exit preserves application menu command");
    DestroyWindow(a); DestroyWindow(b); DestroyWindow(c); DestroyWindow(d);
    fprintf(report, "RESULT %d checks, %d failures\n", checks, failures);
    fclose(report);
    return failures ? 1 : 0;
}

#ifdef _WIN64
int main(void) { return RunTests(); }
#else
void __cdecl PinTestEntry(void) { ExitProcess((UINT)RunTests()); }
#endif
