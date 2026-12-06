#include "filter.h"

#include <windows.h>

#include <atomic>

namespace filter {
namespace {

constexpr UINT kMsgInstall = WM_APP + 1;
constexpr UINT kMsgUninstall = WM_APP + 2;

std::atomic<int> g_thresholdDelta{2 * WHEEL_DELTA};
std::atomic<DWORD> g_gapMs{150};
std::atomic<unsigned long long> g_blocked{0};
std::atomic<bool> g_hookFailed{false};

HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
bool g_activeRequested = false;  // owned by the controlling (UI) thread

// Owned by the hook thread only.
HHOOK g_hook = nullptr;
struct Burst {
    DWORD lastTime = 0;
    int dir = 0;  // 0 = no burst yet
    int accum = 0;
    bool passing = false;
} g_burst;

bool ShouldBlock(int delta, DWORD time) {
    if (delta == 0) return false;
    const int dir = delta > 0 ? 1 : -1;
    const int mag = delta > 0 ? delta : -delta;
    const DWORD gap = time - g_burst.lastTime;  // wrap-around safe

    if (dir != g_burst.dir || gap > g_gapMs.load(std::memory_order_relaxed)) {
        g_burst.dir = dir;
        g_burst.accum = 0;
        g_burst.passing = false;
    }
    g_burst.lastTime = time;

    if (g_burst.passing) return false;

    const int threshold = g_thresholdDelta.load(std::memory_order_relaxed);
    g_burst.accum += mag;
    if (g_burst.accum >= threshold) {
        g_burst.passing = true;
        return false;
    }
    return true;
}

LRESULT CALLBACK MouseProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        // Leave synthesized input (from other software) alone.
        if (!(info->flags & LLMHF_INJECTED)) {
            const int delta = static_cast<short>(HIWORD(info->mouseData));
            if (ShouldBlock(delta, info->time)) {
                g_blocked.fetch_add(1, std::memory_order_relaxed);
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

DWORD WINAPI ThreadProc(LPVOID readyEvent) {
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    SetEvent(static_cast<HANDLE>(readyEvent));

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd == nullptr && msg.message == kMsgInstall) {
            if (!g_hook) {
                g_burst = Burst{};
                g_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, GetModuleHandleW(nullptr), 0);
                g_hookFailed.store(g_hook == nullptr);
            }
            continue;
        }
        if (msg.hwnd == nullptr && msg.message == kMsgUninstall) {
            if (g_hook) {
                UnhookWindowsHookEx(g_hook);
                g_hook = nullptr;
            }
            g_hookFailed.store(false);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
        g_hook = nullptr;
    }
    return 0;
}

}  // namespace

bool Start() {
    if (g_thread) return true;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ready) return false;
    g_thread = CreateThread(nullptr, 0, ThreadProc, ready, 0, &g_threadId);
    if (g_thread) WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
    return g_thread != nullptr;
}

void Stop() {
    if (!g_thread) return;
    PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
    WaitForSingleObject(g_thread, 5000);
    CloseHandle(g_thread);
    g_thread = nullptr;
    g_threadId = 0;
    g_activeRequested = false;
}

void SetParams(int thresholdNotches, int gapMs) {
    g_thresholdDelta.store(thresholdNotches * WHEEL_DELTA);
    g_gapMs.store(static_cast<DWORD>(gapMs));
}

void SetActive(bool active) {
    if (!g_thread || active == g_activeRequested) return;
    g_activeRequested = active;
    PostThreadMessageW(g_threadId, active ? kMsgInstall : kMsgUninstall, 0, 0);
}

bool HookFailed() { return g_hookFailed.load(); }

unsigned long long BlockedCount() { return g_blocked.load(std::memory_order_relaxed); }

}  // namespace filter
