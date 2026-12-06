#pragma once

#include <windows.h>

// Modeless settings dialog: created on demand, destroyed when closed.
void ShowSettingsDialog(HINSTANCE inst);
HWND SettingsDialogHandle();
void SettingsSyncEnabled(bool enabled);
