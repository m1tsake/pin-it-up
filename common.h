#ifndef WINDOWPIN_COMMON_H
#define WINDOWPIN_COMMON_H
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>

#define PIN_CLASS L"WindowPin.Tray.7105c40c.2026"
#define PIN_TITLE L"Pin it up"
#define PIN_LABEL L"\x7f6e\x9876"
#define PIN_SESSION_PROP L"WindowPin.Session.7105c40c"
#define PIN_STOPPING_PROP L"WindowPin.Stopping.7105c40c"
#define PIN_TOGGLE_MESSAGE L"WindowPin.Toggle.7105c40c"
#define PIN_ITEM_TAG ((ULONG_PTR)0x57503131)
#define PIN_SEPARATOR_TAG ((ULONG_PTR)0x57503132)
#define PIN_FIRST_ID 0x6e10
#define PIN_TRAY_MESSAGE (WM_APP + 1)
#define PIN_EXIT_COMMAND 1
#define PIN_CLEAR_COMMAND 2
#define PIN_ABOUT_COMMAND 3
#define PIN_POSITION_FLAGS (SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER)

typedef BOOL (WINAPI *INSTALL_HOOKS)(void);
typedef void (WINAPI *REMOVE_HOOKS)(void);

static int FindPinItem(HMENU menu, UINT *id) {
    int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW item = {0};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_DATA | MIIM_ID;
        if (GetMenuItemInfoW(menu, i, TRUE, &item) && item.dwItemData == PIN_ITEM_TAG) {
            if (id) *id = item.wID;
            return i;
        }
    }
    return -1;
}

static void RemovePinItems(HMENU menu) {
    for (int i = GetMenuItemCount(menu) - 1; i >= 0; --i) {
        MENUITEMINFOW item = {0};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_DATA;
        if (GetMenuItemInfoW(menu, i, TRUE, &item) &&
            (item.dwItemData == PIN_ITEM_TAG || item.dwItemData == PIN_SEPARATOR_TAG))
            DeleteMenu(menu, i, MF_BYPOSITION);
    }
}

static BOOL IsPinTarget(HWND window) {
    return IsWindow(window) && GetAncestor(window, GA_ROOT) == window &&
        (GetWindowLongPtrW(window, GWL_STYLE) & WS_SYSMENU) &&
        !(GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD);
}

static void EventName(wchar_t *buffer, const wchar_t *kind, DWORD pid) {
    wsprintfW(buffer, L"Local\\WindowPin.%s.7105c40c.%lu", kind, (unsigned long)pid);
}
#endif
