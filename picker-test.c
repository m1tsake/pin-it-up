/* Runs the production picker and restoration code on disposable native windows.
   It does not install global hooks or start another tray instance. */
#include "main.c"
#include <stdio.h>

static unsigned checks, failures;

static void Check(BOOL pass, const char *label) {
    ++checks;
    if (!pass) ++failures;
    printf("%s %s\n", pass ? "PASS" : "FAIL", label);
}

static UINT ChoiceId(const WindowChoices *choices, HWND target) {
    for (UINT i = 0; i < choices->count; ++i)
        if (choices->items[i].window == target) return WINDOW_CHOICE_FIRST + i;
    return 0;
}

static HWND Fixture(const wchar_t *title, DWORD style, DWORD exStyle, HWND owner) {
    return CreateWindowExW(exStyle, L"PinItUp.Picker.Fixture", title, style,
                           -30000, -30000, 260, 140, owner, NULL, GetModuleHandleW(NULL), NULL);
}

int main(void) {
    WNDCLASSW wc = {0};
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"PinItUp.Picker.Fixture";
    wc.lpfnWndProc = DefWindowProcW;
    if (!RegisterClassW(&wc)) return 2;
    manager = Fixture(L"Test manager", WS_POPUP, 0, NULL);
    HWND frameless = Fixture(L"Frameless & tool\twindow", WS_POPUP | WS_VISIBLE,
                             WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, NULL);
    HWND standard = Fixture(L"Standard fixture", WS_OVERLAPPEDWINDOW | WS_VISIBLE, WS_EX_NOACTIVATE, NULL);
    HWND originalTop = Fixture(L"Initially topmost", WS_POPUP | WS_VISIBLE,
                               WS_EX_TOPMOST | WS_EX_NOACTIVATE, NULL);
    HWND duplicate = Fixture(L"Standard fixture", WS_POPUP | WS_VISIBLE, WS_EX_NOACTIVATE, NULL);
    HWND hidden = Fixture(L"Hidden fixture", WS_POPUP, 0, NULL);
    HWND untitled = Fixture(L"", WS_POPUP | WS_VISIBLE, WS_EX_NOACTIVATE, NULL);
    HWND owned = Fixture(L"Owned popup", WS_POPUP | WS_VISIBLE, WS_EX_NOACTIVATE, frameless);
    if (!manager || !frameless || !standard || !originalTop || !duplicate || !hidden || !untitled || !owned) return 2;

    WindowChoices choices = BuildWindowChoices();
    UINT borderlessId = ChoiceId(&choices, frameless);
    UINT standardId = ChoiceId(&choices, standard);
    UINT topId = ChoiceId(&choices, originalTop);
    Check(!IsPinTarget(frameless) && borderlessId, "visible frameless tool window is selectable without a system menu");
    Check(standardId && topId, "standard and already-topmost windows are both selectable");
    Check(!ChoiceId(&choices, hidden) && !ChoiceId(&choices, untitled) && !ChoiceId(&choices, owned),
          "hidden, untitled and owned helper windows are omitted");
    wchar_t label[256] = L"";
    GetMenuStringW(choices.menu, borderlessId, label, 256, MF_BYCOMMAND);
    Check(lstrcmpW(label, L"Frameless && tool window") == 0, "window titles preserve literal ampersands and sanitize tabs");
    wchar_t duplicateLabel[256] = L"";
    UINT duplicateId = ChoiceId(&choices, duplicate);
    GetMenuStringW(choices.menu, standardId, label, 256, MF_BYCOMMAND);
    GetMenuStringW(choices.menu, duplicateId, duplicateLabel, 256, MF_BYCOMMAND);
    Check(duplicateId && wcsstr(label, L"260×140") && wcsstr(duplicateLabel, L"260×140") &&
          lstrcmpW(label, duplicateLabel) != 0, "same-title windows get distinct labels with their sizes");
    Check(topId && (GetMenuState(choices.menu, topId, MF_BYCOMMAND) & MF_CHECKED) && borderlessId &&
          !(GetMenuState(choices.menu, borderlessId, MF_BYCOMMAND) & MF_CHECKED),
          "checkmarks reflect native topmost states");
    Check(ToggleChoice(&choices, borderlessId) && Topmost(frameless), "picker pins a window with no standard menu");
    Check(ToggleChoice(&choices, standardId) && Topmost(standard) && Topmost(frameless),
          "picker pins another window without undoing the first");
    WindowChoices refreshed = BuildWindowChoices();
    UINT refreshedId = ChoiceId(&refreshed, frameless);
    Check(refreshedId && (GetMenuState(refreshed.menu, refreshedId, MF_BYCOMMAND) & MF_CHECKED),
          "reopening the picker shows the newly pinned state");
    Check(ToggleChoice(&refreshed, refreshedId) && !Topmost(frameless) && Topmost(standard),
          "selecting a checked window cancels only that window's topmost state");
    Check(ToggleChoice(&choices, topId) && !Topmost(originalTop), "picker can cancel a pre-existing topmost state");
    Check(ToggleChoice(&choices, borderlessId) && Topmost(frameless), "frameless window can be pinned again");
    RestoreChanges();
    Check(!Topmost(frameless) && !Topmost(standard) && Topmost(originalTop),
          "undo or exit restores every original state, including an originally topmost window");
    Check(!GetPropW(frameless, PIN_SESSION_PROP) && !GetPropW(standard, PIN_SESSION_PROP) &&
          !GetPropW(originalTop, PIN_SESSION_PROP), "restore clears session tracking markers");
    DestroyWindow(frameless);
    Check(!ToggleChoice(&choices, borderlessId), "a closed window cannot be toggled from an older list");
    DestroyMenu(choices.menu);
    DestroyMenu(refreshed.menu);
    free(choices.items);
    free(refreshed.items);
    DestroyWindow(untitled);
    DestroyWindow(hidden);
    DestroyWindow(originalTop);
    DestroyWindow(duplicate);
    DestroyWindow(standard);
    DestroyWindow(manager);
    printf("RESULT %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
