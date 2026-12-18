#include "common.h"
#include <dwmapi.h>
#include <stdlib.h>

#define WINDOW_CHOICE_FIRST 100

typedef struct Change {
    HWND window;
    DWORD pid;
    BOOL original, last;
    struct Change *next;
} Change;

typedef struct {
    HWND window;
    DWORD pid, thread;
    wchar_t label[242];
} WindowChoice;

typedef struct {
    HMENU menu;
    WindowChoice *items;
    UINT count, capacity;
} WindowChoices;

static Change *changes;
static HWND manager;
static HINSTANCE app;
static HMODULE hookDll;
static REMOVE_HOOKS removeHooks;
static HANDLE singleInstance, stopEvent, workerProcess;
static NOTIFYICONDATAW tray;
static UINT toggleMessage, taskbarCreated;
static BOOL stopping;

static BOOL Topmost(HWND window) {
    return (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

static BOOL SameWindow(const Change *change) {
    DWORD pid = 0;
    GetWindowThreadProcessId(change->window, &pid);
    return pid == change->pid && GetPropW(change->window, PIN_SESSION_PROP) == (HANDLE)manager;
}

static BOOL ToggleTopmost(HWND window) {
    if (stopping || !IsWindow(window)) return FALSE;
    Change *change = changes;
    while (change && !(change->window == window && SameWindow(change))) change = change->next;
    BOOL before = Topmost(window);
    BOOL desired = !before;
    BOOL fresh = change == NULL;
    if (fresh) {
        change = (Change *)calloc(1, sizeof(*change));
        if (!change) return FALSE;
        change->window = window;
        GetWindowThreadProcessId(window, &change->pid);
        change->original = before;
        if (!SetPropW(window, PIN_SESSION_PROP, (HANDLE)manager)) { free(change); return FALSE; }
    }
    /* One native operation per manual action; never poll or force the Z order. */
    if (!SetWindowPos(window, desired ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
        PIN_POSITION_FLAGS | SWP_ASYNCWINDOWPOS)) {
        if (fresh) { RemovePropW(window, PIN_SESSION_PROP); free(change); }
        return FALSE;
    }
    change->last = desired;
    if (fresh) { change->next = changes; changes = change; }
    return TRUE;
}

static void ToggleWindow(HWND window, UINT id) {
    if (stopping || !IsPinTarget(window)) return;
    UINT ownId = 0;
    if (FindPinItem(GetSystemMenu(window, FALSE), &ownId) >= 0 && ownId == id)
        ToggleTopmost(window);
}

static BOOL IsSelectable(HWND window) {
    if (window == manager || window == GetDesktopWindow() || window == GetShellWindow() ||
        !IsWindowVisible(window) || GetAncestor(window, GA_ROOT) != window) return FALSE;
    LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_CHILD) || (GetWindow(window, GW_OWNER) && !(exStyle & WS_EX_APPWINDOW))) return FALSE;

    /* Some frameless apps, including ChatGPT, use WS_EX_TOOLWINDOW on their main window. */
    wchar_t className[48];
    if (!GetClassNameW(window, className, 48) || lstrcmpW(className, L"Progman") == 0 ||
        lstrcmpW(className, L"WorkerW") == 0 || lstrcmpW(className, L"Shell_TrayWnd") == 0 ||
        lstrcmpW(className, L"Shell_SecondaryTrayWnd") == 0) return FALSE;
    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || !cloaked;
}

static BOOL CALLBACK AddWindowChoice(HWND window, LPARAM context) {
    WindowChoices *choices = (WindowChoices *)context;
    if (!IsSelectable(window)) return TRUE;
    wchar_t title[121];
    int length = GetWindowTextW(window, title, 121);
    if (!length) return TRUE;
    if (length == 120) {
        --length;
        if (title[length - 1] >= 0xd800 && title[length - 1] <= 0xdbff) --length;
        title[length++] = L'\x2026';
    }
    WindowChoice choice = {0};
    choice.window = window;
    int out = 0;
    for (int i = 0; i < length; ++i) {
        wchar_t ch = title[i];
        if (ch == L'&') choice.label[out++] = L'&';
        choice.label[out++] = ch < L' ' ? L' ' : ch;
    }
    choice.label[out] = L'\0';
    choice.thread = GetWindowThreadProcessId(window, &choice.pid);
    if (!choice.thread || !choice.pid) return TRUE;
    if (choices->count == choices->capacity) {
        UINT capacity = choices->capacity ? 2 * choices->capacity : 16;
        if (capacity > 4096) return FALSE;
        WindowChoice *items = (WindowChoice *)realloc(choices->items, capacity * sizeof(*items));
        if (!items) return FALSE;
        choices->items = items;
        choices->capacity = capacity;
    }
    choices->items[choices->count++] = choice;
    return TRUE;
}

static WindowChoices BuildWindowChoices(void) {
    WindowChoices choices = {0};
    choices.menu = CreatePopupMenu();
    if (!choices.menu) return choices;
    EnumWindows(AddWindowChoice, (LPARAM)&choices);
    for (UINT i = 0; i < choices.count; ++i) {
        const WindowChoice *choice = &choices.items[i];
        UINT matches = 0, number = 0;
        for (UINT j = 0; j < choices.count; ++j) {
            if (lstrcmpW(choice->label, choices.items[j].label) != 0) continue;
            ++matches;
            if (j <= i) ++number;
        }
        wchar_t label[320];
        lstrcpyW(label, choice->label);
        if (matches > 1) {
            RECT rect;
            wchar_t *suffix = label + lstrlenW(label);
            if (IsIconic(choice->window)) wsprintfW(suffix, L"  (%u · 已最小化)", number);
            else if (GetWindowRect(choice->window, &rect))
                wsprintfW(suffix, L"  (%u · %ld×%ld)", number,
                          (long)(rect.right - rect.left), (long)(rect.bottom - rect.top));
            else wsprintfW(suffix, L"  (%u)", number);
        }
        if (!AppendMenuW(choices.menu, MF_STRING | (Topmost(choice->window) ? MF_CHECKED : MF_UNCHECKED),
                         WINDOW_CHOICE_FIRST + i, label)) {
            choices.count = i;
            break;
        }
    }
    return choices;
}

static BOOL ToggleChoice(const WindowChoices *choices, UINT command) {
    UINT index = command - WINDOW_CHOICE_FIRST;
    if (index >= choices->count) return FALSE;
    const WindowChoice *choice = &choices->items[index];
    DWORD pid = 0;
    DWORD thread = GetWindowThreadProcessId(choice->window, &pid);
    return thread == choice->thread && pid == choice->pid && IsSelectable(choice->window) &&
           ToggleTopmost(choice->window);
}

static void RestoreChanges(void) {
    Change *change = changes;
    changes = NULL;
    while (change) {
        Change *next = change->next;
        if (SameWindow(change)) {
            /* Respect an application's later change to its own topmost state. */
            if (Topmost(change->window) == change->last && change->last != change->original)
                SetWindowPos(change->window, change->original ? HWND_TOPMOST : HWND_NOTOPMOST,
                    0, 0, 0, 0, PIN_POSITION_FLAGS | SWP_ASYNCWINDOWPOS);
            RemovePropW(change->window, PIN_SESSION_PROP);
        }
        free(change);
        change = next;
    }
}

static BOOL CALLBACK CleanMenu(HWND window, LPARAM unused) {
    (void)unused;
    if (IsPinTarget(window)) {
        HMENU menu = GetSystemMenu(window, FALSE);
        if (menu) RemovePinItems(menu);
    }
    return TRUE;
}

static void AddTray(void) {
    tray.cbSize = sizeof(tray);
    tray.hWnd = manager;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = PIN_TRAY_MESSAGE;
    tray.hIcon = LoadIconW(app, MAKEINTRESOURCEW(1));
    lstrcpyW(tray.szTip, PIN_TITLE L"\xff1a\x8fd0\x884c\x4e2d");
    if (!Shell_NotifyIconW(NIM_ADD, &tray)) {
        MessageBoxW(NULL, L"\x65e0\x6cd5\x521b\x5efa\x6258\x76d8\x56fe\x6807\xff0c\x7a0b\x5e8f\x5c06\x9000\x51fa\x3002", PIN_TITLE, MB_ICONERROR);
        PostMessageW(manager, WM_CLOSE, 0, 0);
    }
}

static void TrayMenu(void) {
    POINT point;
    GetCursorPos(&point);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    WindowChoices choices = BuildWindowChoices();
    if (choices.menu) {
        if (!choices.count)
            AppendMenuW(choices.menu, MF_STRING | MF_GRAYED, 0, L"没有可选窗口");
        if (!AppendMenuW(menu, MF_POPUP, (UINT_PTR)choices.menu, L"选择窗口置顶")) {
            DestroyMenu(choices.menu);
            choices.count = 0;
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(menu, MF_STRING, PIN_CLEAR_COMMAND, L"\x64a4\x9500\x672c\x6b21\x7f6e\x9876\x64cd\x4f5c");
    AppendMenuW(menu, MF_STRING, PIN_ABOUT_COMMAND, L"\x4f7f\x7528\x8bf4\x660e");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, PIN_EXIT_COMMAND, L"\x9000\x51fa");
    SetForegroundWindow(manager);
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
        point.x, point.y, 0, manager, NULL);
    DestroyMenu(menu);
    PostMessageW(manager, WM_NULL, 0, 0);
    if (!stopping && command >= WINDOW_CHOICE_FIRST && command - WINDOW_CHOICE_FIRST < choices.count &&
        !ToggleChoice(&choices, command))
        MessageBoxW(NULL, L"无法切换置顶。窗口可能已关闭，或当前权限不足。", PIN_TITLE,
                    MB_OK | MB_ICONINFORMATION);
    free(choices.items);
    if (command == PIN_EXIT_COMMAND) PostMessageW(manager, WM_CLOSE, 0, 0);
    else if (command == PIN_CLEAR_COMMAND) RestoreChanges();
    else if (command == PIN_ABOUT_COMMAND)
        MessageBoxW(NULL,
            L"\x53f3\x952e\x7a97\x53e3\x6807\x9898\x680f\xff0c\x70b9\x51fb\x201c\x7f6e\x9876\x201d\x3002\n"
            L"\x52fe\x9009\x8868\x793a\x5df2\x7f6e\x9876\xff0c\x518d\x70b9\x4e00\x6b21\x53d6\x6d88\x3002\n\n"
            L"没有标准标题栏菜单的窗口，可从托盘的“选择窗口置顶”操作。\n\n"
            L"\x652f\x6301\x591a\x4e2a\x7a97\x53e3\xff0c\x65e0\x5feb\x6377\x952e\xff0c\x4e0d\x4fdd\x5b58\x8bbe\x7f6e\x3002\n"
            L"\x9000\x51fa\x65f6\x6062\x590d\x672c\x6b21\x6539\x52a8\x3002\n\n"
            L"\x7ba1\x7406\x5458\x7a97\x53e3\x9700\x8981\x4ee5\x7ba1\x7406\x5458\x8eab\x4efd\x8fd0\x884c\x6b64\x5de5\x5177\x3002\n"
            L"受保护的窗口可能无法置顶。",
            PIN_TITLE, MB_OK | MB_ICONINFORMATION);
}

static void Shutdown(void) {
    if (stopping) return;
    stopping = TRUE;
    SetPropW(manager, PIN_STOPPING_PROP, (HANDLE)1);
    if (stopEvent) SetEvent(stopEvent);
    if (removeHooks) removeHooks();
    /* Pump callbacks while the 32-bit installer is removing its hooks. */
    if (workerProcess) {
        DWORD end = GetTickCount() + 3000;
        while ((LONG)(end - GetTickCount()) > 0) {
            DWORD result = MsgWaitForMultipleObjects(1, &workerProcess, FALSE, 100, QS_ALLINPUT);
            if (result == WAIT_OBJECT_0) break;
            MSG msg;
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message != WM_QUIT) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            }
        }
    }
    RestoreChanges();
    EnumWindows(CleanMenu, 0);
    Shell_NotifyIconW(NIM_DELETE, &tray);
    DestroyWindow(manager);
}

static LRESULT CALLBACK ManagerProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == toggleMessage) { ToggleWindow((HWND)wp, (UINT)lp); return 0; }
    if (message == taskbarCreated) { if (!stopping) AddTray(); return 0; }
    switch (message) {
    case PIN_TRAY_MESSAGE:
        if (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP || lp == WM_CONTEXTMENU) TrayMenu();
        return 0;
    case WM_CLOSE: Shutdown(); return 0;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION: if (wp) Shutdown(); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

static BOOL StartWorker(const wchar_t *directory) {
    wchar_t name[128];
    DWORD pid = GetCurrentProcessId();
    EventName(name, L"Stop", pid);
    stopEvent = CreateEventW(NULL, TRUE, FALSE, name);
    EventName(name, L"Ready", pid);
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, name);
    if (!stopEvent || !ready) return FALSE;
    wchar_t path[MAX_PATH], command[MAX_PATH + 64];
    wsprintfW(path, L"%s\\support\\pin-worker32.exe", directory);
    wsprintfW(command, L"\"%s\" %lu", path, (unsigned long)pid);
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process = {0};
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, CREATE_NO_WINDOW,
        NULL, directory, &startup, &process)) { CloseHandle(ready); return FALSE; }
    CloseHandle(process.hThread);
    workerProcess = process.hProcess;
    HANDLE handles[] = {ready, workerProcess};
    DWORD result = WaitForMultipleObjects(2, handles, FALSE, 7000);
    CloseHandle(ready);
    return result == WAIT_OBJECT_0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, LPWSTR line, int show) {
    (void)prev; (void)show;
    app = instance;
    if (wcscmp(line, L"--exit") == 0) {
        HWND existing = FindWindowW(PIN_CLASS, NULL);
        if (existing) PostMessageW(existing, WM_CLOSE, 0, 0);
        return 0;
    }
    singleInstance = CreateMutexW(NULL, FALSE, L"Local\\WindowPin.Instance.7105c40c");
    if (!singleInstance || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    toggleMessage = RegisterWindowMessageW(PIN_TOGGLE_MESSAGE);
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = ManagerProc;
    wc.hInstance = instance;
    wc.lpszClassName = PIN_CLASS;
    if (!RegisterClassW(&wc)) return 1;
    manager = CreateWindowExW(WS_EX_TOOLWINDOW, PIN_CLASS, PIN_TITLE, WS_POPUP,
        0, 0, 0, 0, NULL, NULL, instance, NULL);
    if (!manager) return 2;
    wchar_t directory[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameW(NULL, directory, MAX_PATH);
    wchar_t *slash = wcsrchr(directory, L'\\');
    if (!slash) return 3;
    *slash = 0;
    wsprintfW(path, L"%s\\support\\pin64.dll", directory);
    hookDll = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    INSTALL_HOOKS install = hookDll ? (INSTALL_HOOKS)GetProcAddress(hookDll, "InstallHooks") : NULL;
    removeHooks = hookDll ? (REMOVE_HOOKS)GetProcAddress(hookDll, "RemoveHooks") : NULL;
    if (!install || !removeHooks || !StartWorker(directory) || !install()) {
        MessageBoxW(NULL,
            L"\x542f\x52a8\x5931\x8d25\x3002\x8bf7\x5b8c\x6574\x89e3\x538b\x6587\x4ef6\x5939\xff0c\x4fdd\x7559 support \x6587\x4ef6\x5939\x3002",
            PIN_TITLE, MB_OK | MB_ICONERROR);
        Shutdown();
    } else AddTray();
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (hookDll) FreeLibrary(hookDll);
    if (workerProcess) CloseHandle(workerProcess);
    if (stopEvent) CloseHandle(stopEvent);
    if (singleInstance) CloseHandle(singleInstance);
    return 0;
}
