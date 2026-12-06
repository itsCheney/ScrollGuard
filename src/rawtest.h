#pragma once

#include <windows.h>

// Diagnostic window: registers for Raw Input (the path games read the mouse
// from) and counts wheel events seen through Raw Input and through ordinary
// window messages, next to the number of events the hook blocked. Filtering
// is forced on while the window is open.
void ShowRawInputTest(HINSTANCE inst);
