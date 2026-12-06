// ScrollGuard: filters small, accidental mouse-wheel scrolls.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <windowsx.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app.h"
#include "config.h"
#include "filter.h"
#include "icons.h"
#include "resource.h"
#include "settings.h"

namespace {

constexpr UINT WM_TRAY = WM_APP + 10;
constexpr UINT WM_SHOW_SETTINGS = WM_APP + 11;
constexpr UINT kTrayUid = 1;
constexpr int kHotkeyId = 1;
constexpr UINT_PTR kForegroundTimer = 1;
const wchar_t kWindowClass[] = L"ScrollGuardHiddenWindow";
const wchar_t kMutexName[] = L"Local\\ScrollGuard_SingleInstance";

enum State { kActive = 0, kIdle = 1, kPaused = 2 };
const COLORREF kStateColors[] = {RGB(0x2E, 0xB8, 0x72), RGB(0xE8, 0xA3, 0x3D), RGB(0x8A, 0x8A, 0x8A)};

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
UINT g_taskbarCreated = 0;
Config g_cfg;
std::vector<std::wstring> g_targets;
bool g_targetForeground = false;
DWORD g_lastForegroundPid = static_cast<DWORD>(-1);
HWINEVENTHOOK g_winEvent = nullptr;
HICON g_stateIcons[3] = {};
HICON g_appIconSmall = nullptr;
HICON g_appIconLarge = nullptr;
State g_state = kPaused;
bool g_trayAdded = false;
bool g_hotkeyOk = true;
bool g_testMode = false;

const wchar_t* StateText(State s) {
    switch (s) {
        case kActive: return L"生效中";
        case kIdle: return L"待机（目标程序不在前台）";
        default: return L"已暂停";
    }
}

void TrayUpdate(bool add) {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = kTrayUid;
    nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = g_stateIcons[g_state];
    std::wstring tip = std::wstring(L"ScrollGuard - ") + StateText(g_state);
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    if (add) {
        g_trayAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
    } else if (g_trayAdded) {
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }
}

void TrayBalloon(const wchar_t* title, const std::wstring& text, DWORD flags) {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = kTrayUid;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = flags;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void UpdateState() {
    const bool active = g_testMode || (g_cfg.enabled && (g_cfg.globalMode || g_targetForeground));
    filter::SetActive(active);
    const State s = !active && !g_cfg.enabled ? kPaused : (active ? kActive : kIdle);
    if (s != g_state) {
        g_state = s;
        TrayUpdate(false);
    }
}

// Looks up an executable name from the system process list. This deliberately
// does NOT open a handle to the process: anti-cheat software watches for
// handles opened to the game, and a snapshot of the process list (the same
// data Task Manager shows) never touches the target process itself.
std::wstring ProcessNameByPid(DWORD pid) {
    std::wstring name;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return name;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID == pid) {
            name = pe.szExeFile;
            CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
            break;
        }
    }
    CloseHandle(snap);
    return name;
}

void CheckForeground(bool force) {
    if (g_cfg.globalMode) {
        // Global mode never needs to know which program is in front.
        g_lastForegroundPid = static_cast<DWORD>(-1);
        if (g_targetForeground || force) {
            g_targetForeground = false;
            UpdateState();
        }
        return;
    }

    DWORD pid = 0;
    if (HWND fg = GetForegroundWindow()) GetWindowThreadProcessId(fg, &pid);
    if (!force && pid == g_lastForegroundPid) return;
    g_lastForegroundPid = pid;

    bool match = false;
    if (pid != 0 && !g_targets.empty()) {
        const std::wstring name = ProcessNameByPid(pid);
        match = !name.empty() &&
                std::find(g_targets.begin(), g_targets.end(), name) != g_targets.end();
    }
    if (match != g_targetForeground || force) {
        g_targetForeground = match;
        UpdateState();
    }
}

void CALLBACK OnWinEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    CheckForeground(false);
}

void RegisterToggleHotkey() {
    UnregisterHotKey(g_hwnd, kHotkeyId);
    g_hotkeyOk = true;
    if (g_cfg.hotkeyVk != 0) {
        g_hotkeyOk = RegisterHotKey(g_hwnd, kHotkeyId, g_cfg.hotkeyMods | MOD_NOREPEAT,
                                    g_cfg.hotkeyVk) != FALSE;
    }
}

void ApplyRuntime() {
    g_targets = ParseProcessList(g_cfg.processes);
    filter::SetParams(g_cfg.threshold, g_cfg.gapMs);
    RegisterToggleHotkey();
    CheckForeground(true);
    UpdateState();
}

void ToggleEnabled(bool fromHotkey) {
    g_cfg.enabled = !g_cfg.enabled;
    SaveConfig(g_cfg);
    UpdateState();
    SettingsSyncEnabled(g_cfg.enabled);
    if (fromHotkey && g_cfg.beep) Beep(g_cfg.enabled ? 1046 : 523, 70);
}

void ShowTrayMenu(int x, int y) {
    HMENU menu = CreatePopupMenu();
    std::wstring toggle = L"启用过滤";
    if (g_cfg.hotkeyVk != 0) toggle += L"\t" + HotkeyToString(g_cfg.hotkeyVk, g_cfg.hotkeyMods);
    AppendMenuW(menu, MF_STRING | (g_cfg.enabled ? MF_CHECKED : 0), ID_TRAY_TOGGLE, toggle.c_str());
    AppendMenuW(menu, MF_STRING, ID_TRAY_SETTINGS, L"设置...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"退出");
    SetMenuDefaultItem(menu, ID_TRAY_SETTINGS, FALSE);

    SetForegroundWindow(g_hwnd);
    UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    TrackPopupMenuEx(menu, align | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, x, y, g_hwnd, nullptr);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == g_taskbarCreated && g_taskbarCreated != 0) {
        TrayUpdate(true);  // Explorer restarted
        return 0;
    }
    switch (msg) {
        case WM_TRAY:
            switch (LOWORD(lParam)) {
                case WM_CONTEXTMENU:
                    ShowTrayMenu(GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam));
                    break;
                case WM_LBUTTONDBLCLK:
                    ShowSettingsDialog(g_inst);
                    break;
            }
            return 0;
        case WM_SHOW_SETTINGS:
            ShowSettingsDialog(g_inst);
            return 0;
        case WM_HOTKEY:
            if (wParam == kHotkeyId) ToggleEnabled(true);
            return 0;
        case WM_TIMER:
            if (wParam == kForegroundTimer) CheckForeground(false);
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case ID_TRAY_TOGGLE: ToggleEnabled(false); break;
                case ID_TRAY_SETTINGS: ShowSettingsDialog(g_inst); break;
                case ID_TRAY_EXIT:
                    if (HWND dlg = SettingsDialogHandle()) DestroyWindow(dlg);
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool IsExtendedKey(UINT vk) {
    switch (vk) {
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_DIVIDE: case VK_NUMLOCK:
        case VK_SNAPSHOT: case VK_RCONTROL: case VK_RMENU:
            return true;
        default:
            return false;
    }
}

}  // namespace

const Config& AppConfig() { return g_cfg; }

bool AppApplyConfig(const Config& cfg) {
    g_cfg = cfg;
    ApplyRuntime();
    return SaveConfig(g_cfg);
}

bool AppHotkeyOk() { return g_hotkeyOk; }

std::wstring AppStatusText() {
    std::wstring s = L"状态：";
    s += StateText(g_state);
    if (filter::HookFailed()) s += L"（钩子安装失败）";
    s += L"　|　本次运行已拦截 " + std::to_wstring(filter::BlockedCount()) + L" 次";
    return s;
}

std::wstring HotkeyToString(UINT vk, UINT mods) {
    std::wstring s;
    if (mods & MOD_WIN) s += L"Win+";
    if (mods & MOD_CONTROL) s += L"Ctrl+";
    if (mods & MOD_ALT) s += L"Alt+";
    if (mods & MOD_SHIFT) s += L"Shift+";
    LONG lp = static_cast<LONG>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16);
    if (IsExtendedKey(vk)) lp |= 1 << 24;
    wchar_t name[64] = {};
    if (GetKeyNameTextW(lp, name, ARRAYSIZE(name)) > 0) {
        s += name;
    } else {
        wchar_t hex[16];
        wsprintfW(hex, L"0x%02X", vk);
        s += hex;
    }
    return s;
}

HICON AppIcon(bool large) { return large ? g_appIconLarge : g_appIconSmall; }

void AppSetTestMode(bool on) {
    g_testMode = on;
    UpdateState();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // Already running: open the settings of the existing instance instead.
        if (HWND other = FindWindowW(kWindowClass, nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_SHOW_SETTINGS, 0, 0);
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    g_inst = inst;
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_HOTKEY_CLASS | ICC_UPDOWN_CLASS};
    InitCommonControlsEx(&icc);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    const int small = GetSystemMetrics(SM_CXSMICON);
    for (int i = 0; i < 3; ++i) g_stateIcons[i] = CreateStateIcon(small, kStateColors[i]);
    g_appIconSmall = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                   small, small, 0));
    g_appIconLarge = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                   GetSystemMetrics(SM_CXICON),
                                                   GetSystemMetrics(SM_CYICON), 0));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hIcon = g_appIconLarge;
    wc.hIconSm = g_appIconSmall;
    wc.lpszClassName = kWindowClass;
    RegisterClassExW(&wc);
    g_hwnd = CreateWindowExW(0, kWindowClass, L"ScrollGuard", WS_OVERLAPPED, 0, 0, 0, 0, nullptr,
                             nullptr, inst, nullptr);
    if (!g_hwnd) return 1;

    const bool firstRun = !ConfigFileExists();
    LoadConfig(g_cfg);
    if (firstRun) SaveConfig(g_cfg);

    if (!filter::Start()) {
        MessageBoxW(nullptr, L"无法启动滚轮过滤线程。", L"ScrollGuard", MB_ICONERROR);
        return 1;
    }

    g_state = g_cfg.enabled ? kIdle : kPaused;
    TrayUpdate(true);
    ApplyRuntime();

    g_winEvent = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                 OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    SetTimer(g_hwnd, kForegroundTimer, 1000, nullptr);  // fallback in case an event is missed

    if (IsAutostartEnabled()) SetAutostart(true);  // keep the path current if the exe moved

    if (firstRun) {
        TrayBalloon(L"ScrollGuard 已在托盘运行",
                    L"双击托盘图标打开设置，右键查看菜单。", NIIF_INFO);
    }
    if (!g_hotkeyOk) {
        TrayBalloon(L"快捷键注册失败",
                    HotkeyToString(g_cfg.hotkeyVk, g_cfg.hotkeyMods) +
                        L" 已被其他程序占用，请在设置中更换。",
                    NIIF_WARNING);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        HWND dlg = SettingsDialogHandle();
        if (dlg && IsDialogMessageW(dlg, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_winEvent) UnhookWinEvent(g_winEvent);
    filter::Stop();
    if (g_trayAdded) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = g_hwnd;
        nid.uID = kTrayUid;
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    for (HICON icon : g_stateIcons) {
        if (icon) DestroyIcon(icon);
    }
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return static_cast<int>(msg.wParam);
}
