#include "common.h"

static HINSTANCE module;
static HHOOK sentHook, postedHook;

static HWND RunningManager(void) {
    HWND manager = FindWindowW(PIN_CLASS, NULL);
    return manager && !GetPropW(manager, PIN_STOPPING_PROP) ? manager : NULL;
}

/* Ignore architecture-mismatch callbacks delivered in the installer process.
   Each native hook handles only windows belonging to its own process. */
static BOOL InTargetProcess(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId() && IsPinTarget(window);
}

static void UpdateMenu(HWND window, HMENU menu) {
    if (!menu || !InTargetProcess(window) || menu != GetSystemMenu(window, FALSE)) return;
    if (!RunningManager()) { RemovePinItems(menu); return; }
    UINT id = 0;
    int position = FindPinItem(menu, &id);
    if (position < 0) {
        /* Do not steal an application's existing system-menu command ID. */
        for (id = PIN_FIRST_ID; id >= 0x1000; id -= 0x10) {
            MENUITEMINFOW existing = {0};
            existing.cbSize = sizeof(existing);
            existing.fMask = MIIM_ID;
            if (!GetMenuItemInfoW(menu, id, FALSE, &existing)) break;
        }
        if (id < 0x1000) return;
        RemovePinItems(menu);
        MENUITEMINFOW item = {0};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_ID | MIIM_STRING | MIIM_DATA | MIIM_STATE;
        item.wID = id;
        item.dwTypeData = (wchar_t *)PIN_LABEL;
        item.dwItemData = PIN_ITEM_TAG;
        item.fState = (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) ? MFS_CHECKED : MFS_UNCHECKED;
        if (!InsertMenuItemW(menu, 0, TRUE, &item)) return;
        MENUITEMINFOW separator = {0};
        separator.cbSize = sizeof(separator);
        separator.fMask = MIIM_FTYPE | MIIM_DATA;
        separator.fType = MFT_SEPARATOR;
        separator.dwItemData = PIN_SEPARATOR_TAG;
        InsertMenuItemW(menu, 1, TRUE, &separator);
    } else {
        CheckMenuItem(menu, id, MF_BYCOMMAND |
            ((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) ? MF_CHECKED : MF_UNCHECKED));
    }
}

static BOOL ForwardCommand(HWND window, WPARAM command) {
    if (!InTargetProcess(window)) return FALSE;
    HMENU menu = GetSystemMenu(window, FALSE);
    UINT id = 0;
    if (FindPinItem(menu, &id) < 0 || (command & 0xfff0) != id) return FALSE;
    HWND manager = RunningManager();
    if (manager) PostMessageW(manager, RegisterWindowMessageW(PIN_TOGGLE_MESSAGE),
        (WPARAM)window, (LPARAM)id);
    return TRUE;
}

/* After the application's own menu initialization, insert/update our item.
   Observe synchronous commands without changing the application's wndproc. */
static LRESULT CALLBACK SentProc(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0) {
        const CWPRETSTRUCT *msg = (const CWPRETSTRUCT *)lp;
        if (msg->message == WM_INITMENU || msg->message == WM_INITMENUPOPUP)
            UpdateMenu(msg->hwnd, (HMENU)msg->wParam);
        else if (msg->message == WM_SYSCOMMAND)
            ForwardCommand(msg->hwnd, msg->wParam);
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

/* Posted commands are consumed before DispatchMessage, avoiding a second toggle. */
static LRESULT CALLBACK PostedProc(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0 && wp == PM_REMOVE) {
        MSG *msg = (MSG *)lp;
        if (msg->message == WM_SYSCOMMAND && ForwardCommand(msg->hwnd, msg->wParam)) {
            msg->message = WM_NULL;
            msg->wParam = 0;
            msg->lParam = 0;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

__declspec(dllexport) BOOL WINAPI InstallHooks(void) {
    sentHook = SetWindowsHookExW(WH_CALLWNDPROCRET, SentProc, module, 0);
    if (!sentHook) return FALSE;
    postedHook = SetWindowsHookExW(WH_GETMESSAGE, PostedProc, module, 0);
    if (!postedHook) { UnhookWindowsHookEx(sentHook); sentHook = NULL; return FALSE; }
    return TRUE;
}

__declspec(dllexport) void WINAPI RemoveHooks(void) {
    if (postedHook) { UnhookWindowsHookEx(postedHook); postedHook = NULL; }
    if (sentHook) { UnhookWindowsHookEx(sentHook); sentHook = NULL; }
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) { module = instance; DisableThreadLibraryCalls(instance); }
    return TRUE;
}
