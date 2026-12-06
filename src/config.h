#pragma once

#include <windows.h>

#include <string>
#include <vector>

constexpr int kMinThreshold = 2;
constexpr int kMaxThreshold = 10;
constexpr int kMinGapMs = 20;
constexpr int kMaxGapMs = 1000;

struct Config {
    bool enabled = true;
    bool globalMode = false;             // false: only when a target process is in the foreground
    std::wstring processes = L"cs2.exe";  // separated by ';'
    int threshold = 2;                   // notches needed before scrolling passes
    int gapMs = 150;                     // max gap between notches of one continuous scroll
    UINT hotkeyVk = VK_F10;              // 0 = no hotkey
    UINT hotkeyMods = MOD_CONTROL | MOD_ALT;
    bool beep = true;
};

bool ConfigFileExists();
void LoadConfig(Config& cfg);
bool SaveConfig(const Config& cfg);

// Lower-cased executable names from a ';' / ',' / whitespace separated list.
std::vector<std::wstring> ParseProcessList(const std::wstring& list);

std::wstring ExePath();
bool IsAutostartEnabled();
bool SetAutostart(bool enable);
