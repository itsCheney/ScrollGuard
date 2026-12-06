#include "settings.h"

#include <commctrl.h>

#include <string>

#include "app.h"
#include "config.h"
#include "rawtest.h"
#include "resource.h"

namespace {

constexpr UINT_PTR kStatusTimer = 1;
HWND g_dlg = nullptr;

WORD ToHotkeyControl(UINT vk, UINT mods) {
    BYTE f = 0;
    if (mods & MOD_SHIFT) f |= HOTKEYF_SHIFT;
    if (mods & MOD_CONTROL) f |= HOTKEYF_CONTROL;
    if (mods & MOD_ALT) f |= HOTKEYF_ALT;
    return MAKEWORD(static_cast<BYTE>(vk), f);
}

void FromHotkeyControl(WORD hk, UINT& vk, UINT& mods) {
    vk = LOBYTE(hk);
    const BYTE f = HIBYTE(hk);
    mods = 0;
    if (f & HOTKEYF_SHIFT) mods |= MOD_SHIFT;
    if (f & HOTKEYF_CONTROL) mods |= MOD_CONTROL;
    if (f & HOTKEYF_ALT) mods |= MOD_ALT;
    if (vk == 0) mods = 0;
}

void UpdateModeControls(HWND dlg) {
    const bool processMode = IsDlgButtonChecked(dlg, IDC_MODE_PROCESS) == BST_CHECKED;
    EnableWindow(GetDlgItem(dlg, IDC_PROCESSES), processMode);
}

void LoadIntoDialog(HWND dlg, const Config& c) {
    CheckDlgButton(dlg, IDC_ENABLED, c.enabled ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemInt(dlg, IDC_THRESHOLD, c.threshold, FALSE);
    SetDlgItemInt(dlg, IDC_GAP, c.gapMs, FALSE);
    CheckRadioButton(dlg, IDC_MODE_PROCESS, IDC_MODE_GLOBAL,
                     c.globalMode ? IDC_MODE_GLOBAL : IDC_MODE_PROCESS);
    SetDlgItemTextW(dlg, IDC_PROCESSES, c.processes.c_str());
    SendDlgItemMessageW(dlg, IDC_HOTKEY, HKM_SETHOTKEY, ToHotkeyControl(c.hotkeyVk, c.hotkeyMods), 0);
    CheckDlgButton(dlg, IDC_BEEP, c.beep ? BST_CHECKED : BST_UNCHECKED);
    UpdateModeControls(dlg);
}

void UpdateStatus(HWND dlg) {
    SetDlgItemTextW(dlg, IDC_STATUS, AppStatusText().c_str());
}

bool ReadRange(HWND dlg, int id, int lo, int hi, const wchar_t* what, int& out) {
    BOOL ok = FALSE;
    const UINT v = GetDlgItemInt(dlg, id, &ok, FALSE);
    if (!ok || static_cast<int>(v) < lo || static_cast<int>(v) > hi) {
        const std::wstring text = std::wstring(what) + L"应在 " + std::to_wstring(lo) + L" 到 " +
                                  std::to_wstring(hi) + L" 之间。";
        MessageBoxW(dlg, text.c_str(), L"ScrollGuard", MB_ICONWARNING);
        SetFocus(GetDlgItem(dlg, id));
        SendDlgItemMessageW(dlg, id, EM_SETSEL, 0, -1);
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

bool Apply(HWND dlg) {
    Config c = AppConfig();
    if (!ReadRange(dlg, IDC_THRESHOLD, kMinThreshold, kMaxThreshold, L"放行格数", c.threshold)) return false;
    if (!ReadRange(dlg, IDC_GAP, kMinGapMs, kMaxGapMs, L"间隔毫秒数", c.gapMs)) return false;

    c.enabled = IsDlgButtonChecked(dlg, IDC_ENABLED) == BST_CHECKED;
    c.globalMode = IsDlgButtonChecked(dlg, IDC_MODE_GLOBAL) == BST_CHECKED;
    c.beep = IsDlgButtonChecked(dlg, IDC_BEEP) == BST_CHECKED;

    wchar_t buf[2048];
    GetDlgItemTextW(dlg, IDC_PROCESSES, buf, ARRAYSIZE(buf));
    const auto names = ParseProcessList(buf);
    if (!c.globalMode && names.empty()) {
        MessageBoxW(dlg, L"请至少填写一个程序名（例如 game.exe），或选择“始终生效”。",
                    L"ScrollGuard", MB_ICONWARNING);
        SetFocus(GetDlgItem(dlg, IDC_PROCESSES));
        return false;
    }
    c.processes.clear();
    for (const auto& n : names) {
        if (!c.processes.empty()) c.processes += L";";
        c.processes += n;
    }
    SetDlgItemTextW(dlg, IDC_PROCESSES, c.processes.c_str());

    const WORD hk = static_cast<WORD>(SendDlgItemMessageW(dlg, IDC_HOTKEY, HKM_GETHOTKEY, 0, 0));
    FromHotkeyControl(hk, c.hotkeyVk, c.hotkeyMods);

    const bool saved = AppApplyConfig(c);

    const bool wantAutostart = IsDlgButtonChecked(dlg, IDC_AUTOSTART) == BST_CHECKED;
    bool autostartOk = true;
    if (wantAutostart != IsAutostartEnabled()) autostartOk = SetAutostart(wantAutostart);

    std::wstring problems;
    if (!saved) problems += L"• 无法写入配置文件（程序所在目录可能没有写入权限）。\n";
    if (!AppHotkeyOk())
        problems += L"• 快捷键 " + HotkeyToString(c.hotkeyVk, c.hotkeyMods) + L" 已被其他程序占用。\n";
    if (!autostartOk) problems += L"• 无法修改开机自动启动设置。\n";
    if (!problems.empty()) MessageBoxW(dlg, problems.c_str(), L"ScrollGuard", MB_ICONWARNING);

    UpdateStatus(dlg);
    return true;
}

void InitSpin(HWND dlg, int id, int lo, int hi) {
    SendDlgItemMessageW(dlg, id, UDM_SETRANGE32, lo, hi);
}

INT_PTR CALLBACK DialogProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM) {
    switch (msg) {
        case WM_INITDIALOG:
            SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(AppIcon(true)));
            SendMessageW(dlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(AppIcon(false)));
            InitSpin(dlg, IDC_THRESHOLD_SPIN, kMinThreshold, kMaxThreshold);
            InitSpin(dlg, IDC_GAP_SPIN, kMinGapMs, kMaxGapMs);
            {
                UDACCEL accel{0, 10};  // the control copies this
                SendDlgItemMessageW(dlg, IDC_GAP_SPIN, UDM_SETACCEL, 1,
                                    reinterpret_cast<LPARAM>(&accel));
            }
            SendDlgItemMessageW(dlg, IDC_THRESHOLD, EM_LIMITTEXT, 2, 0);
            SendDlgItemMessageW(dlg, IDC_GAP, EM_LIMITTEXT, 4, 0);
            LoadIntoDialog(dlg, AppConfig());
            CheckDlgButton(dlg, IDC_AUTOSTART, IsAutostartEnabled() ? BST_CHECKED : BST_UNCHECKED);
            UpdateStatus(dlg);
            SetTimer(dlg, kStatusTimer, 500, nullptr);
            return TRUE;

        case WM_TIMER:
            if (wParam == kStatusTimer) UpdateStatus(dlg);
            return TRUE;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK:
                    if (Apply(dlg)) DestroyWindow(dlg);
                    return TRUE;
                case IDCANCEL:
                    DestroyWindow(dlg);
                    return TRUE;
                case IDC_APPLY:
                    Apply(dlg);
                    return TRUE;
                case IDC_DEFAULTS:
                    LoadIntoDialog(dlg, Config{});
                    return TRUE;
                case IDC_RAWTEST:
                    ShowRawInputTest(reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(dlg, GWLP_HINSTANCE)));
                    return TRUE;
                case IDC_HOTKEY_CLEAR:
                    SendDlgItemMessageW(dlg, IDC_HOTKEY, HKM_SETHOTKEY, 0, 0);
                    return TRUE;
                case IDC_MODE_PROCESS:
                case IDC_MODE_GLOBAL:
                    UpdateModeControls(dlg);
                    return TRUE;
            }
            break;

        case WM_DESTROY:
            KillTimer(dlg, kStatusTimer);
            g_dlg = nullptr;
            return TRUE;
    }
    return FALSE;
}

}  // namespace

void ShowSettingsDialog(HINSTANCE inst) {
    if (!g_dlg) {
        g_dlg = CreateDialogParamW(inst, MAKEINTRESOURCEW(IDD_SETTINGS), nullptr, DialogProc, 0);
        if (!g_dlg) return;
    }
    if (IsIconic(g_dlg)) ShowWindow(g_dlg, SW_RESTORE);
    ShowWindow(g_dlg, SW_SHOW);
    SetForegroundWindow(g_dlg);
}

HWND SettingsDialogHandle() { return g_dlg; }

void SettingsSyncEnabled(bool enabled) {
    if (g_dlg) CheckDlgButton(g_dlg, IDC_ENABLED, enabled ? BST_CHECKED : BST_UNCHECKED);
}
