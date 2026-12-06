#pragma once

#include <windows.h>

#include <string>

#include "config.h"

// Shared application state, implemented in main.cpp.

const Config& AppConfig();
// Applies the configuration immediately; returns false if it could not be saved.
bool AppApplyConfig(const Config& cfg);
bool AppHotkeyOk();
std::wstring AppStatusText();
std::wstring HotkeyToString(UINT vk, UINT mods);
HICON AppIcon(bool large);
// Forces filtering on (globally) while the input test window is open.
void AppSetTestMode(bool on);
