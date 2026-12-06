#include "config.h"

#include <algorithm>

namespace {

const wchar_t kSection[] = L"ScrollGuard";
const wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t kRunValue[] = L"ScrollGuard";

std::wstring IniPath() {
    std::wstring path = ExePath();
    const size_t slash = path.find_last_of(L"\\/");
    path.resize(slash == std::wstring::npos ? 0 : slash + 1);
    return path + L"ScrollGuard.ini";
}

int ReadInt(const std::wstring& ini, const wchar_t* key, int def, int lo, int hi) {
    const int v = static_cast<int>(GetPrivateProfileIntW(kSection, key, def, ini.c_str()));
    return std::clamp(v, lo, hi);
}

bool WriteStr(const std::wstring& ini, const wchar_t* key, const std::wstring& value) {
    return WritePrivateProfileStringW(kSection, key, value.c_str(), ini.c_str()) != FALSE;
}

bool WriteInt(const std::wstring& ini, const wchar_t* key, int value) {
    return WriteStr(ini, key, std::to_wstring(value));
}

}  // namespace

std::wstring ExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n < buf.size()) {
            buf.resize(n);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

bool ConfigFileExists() {
    return GetFileAttributesW(IniPath().c_str()) != INVALID_FILE_ATTRIBUTES;
}

void LoadConfig(Config& cfg) {
    const Config def;
    const std::wstring ini = IniPath();
    cfg.enabled = ReadInt(ini, L"Enabled", def.enabled, 0, 1) != 0;
    cfg.globalMode = ReadInt(ini, L"GlobalMode", def.globalMode, 0, 1) != 0;
    cfg.threshold = ReadInt(ini, L"Threshold", def.threshold, kMinThreshold, kMaxThreshold);
    cfg.gapMs = ReadInt(ini, L"GapMs", def.gapMs, kMinGapMs, kMaxGapMs);
    cfg.hotkeyVk = static_cast<UINT>(ReadInt(ini, L"HotkeyVk", static_cast<int>(def.hotkeyVk), 0, 0xFE));
    cfg.hotkeyMods = static_cast<UINT>(
        ReadInt(ini, L"HotkeyMods", static_cast<int>(def.hotkeyMods), 0, 0xF));
    cfg.beep = ReadInt(ini, L"Beep", def.beep, 0, 1) != 0;

    wchar_t buf[2048];
    GetPrivateProfileStringW(kSection, L"Processes", def.processes.c_str(), buf, 2048, ini.c_str());
    cfg.processes = buf;
}

bool SaveConfig(const Config& cfg) {
    const std::wstring ini = IniPath();
    if (!ConfigFileExists()) {
        // A UTF-16 BOM makes the profile API write Unicode text.
        HANDLE h = CreateFileW(ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        const unsigned char bom[2] = {0xFF, 0xFE};
        DWORD written = 0;
        WriteFile(h, bom, sizeof(bom), &written, nullptr);
        CloseHandle(h);
    }
    bool ok = true;
    ok &= WriteInt(ini, L"Enabled", cfg.enabled);
    ok &= WriteInt(ini, L"GlobalMode", cfg.globalMode);
    ok &= WriteStr(ini, L"Processes", cfg.processes);
    ok &= WriteInt(ini, L"Threshold", cfg.threshold);
    ok &= WriteInt(ini, L"GapMs", cfg.gapMs);
    ok &= WriteInt(ini, L"HotkeyVk", static_cast<int>(cfg.hotkeyVk));
    ok &= WriteInt(ini, L"HotkeyMods", static_cast<int>(cfg.hotkeyMods));
    ok &= WriteInt(ini, L"Beep", cfg.beep);
    return ok;
}

std::vector<std::wstring> ParseProcessList(const std::wstring& list) {
    std::vector<std::wstring> out;
    std::wstring cur;
    auto flush = [&] {
        if (!cur.empty()) {
            CharLowerBuffW(cur.data(), static_cast<DWORD>(cur.size()));
            if (std::find(out.begin(), out.end(), cur) == out.end()) out.push_back(cur);
            cur.clear();
        }
    };
    for (wchar_t c : list) {
        if (c == L';' || c == L',' || c == L'|' || c == L'\r' || c == L'\n') {
            flush();
        } else if (!(cur.empty() && (c == L' ' || c == L'\t'))) {
            cur.push_back(c);
        }
    }
    flush();
    for (auto& s : out) {
        while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    }
    out.erase(std::remove(out.begin(), out.end(), std::wstring()), out.end());
    return out;
}

bool IsAutostartEnabled() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    const bool exists =
        RegQueryValueExW(key, kRunValue, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return exists;
}

bool SetAutostart(bool enable) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS rc;
    if (enable) {
        const std::wstring cmd = L"\"" + ExePath() + L"\"";
        rc = RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        rc = RegDeleteValueW(key, kRunValue);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}
