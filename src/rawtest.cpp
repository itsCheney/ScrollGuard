#include "rawtest.h"

#include <string>

#include "app.h"
#include "filter.h"

namespace {

const wchar_t kClass[] = L"ScrollGuardRawInputTest";
constexpr UINT_PTR kRefreshTimer = 1;
constexpr int kResetButton = 100;

HWND g_wnd = nullptr;
HFONT g_font = nullptr;
unsigned long long g_raw = 0;
unsigned long long g_legacy = 0;
unsigned long long g_blockedBase = 0;
std::wstring g_lastEvent = L"（尚无）";

int Scale(HWND hwnd, int v) { return MulDiv(v, GetDpiForWindow(hwnd), 96); }

void Reset() {
    g_raw = 0;
    g_legacy = 0;
    g_blockedBase = filter::BlockedCount();
    g_lastEvent = L"（尚无）";
}

void RecordEvent(const wchar_t* source, int delta) {
    const unsigned long long blocked = filter::BlockedCount() - g_blockedBase;
    g_lastEvent = std::wstring(source) + (delta > 0 ? L" ↑ " : L" ↓ ") +
                  std::to_wstring(delta > 0 ? delta : -delta) + L"　（此时累计拦截 " +
                  std::to_wstring(blocked) + L"）";
}

void LayoutFont(HWND hwnd) {
    if (g_font) DeleteObject(g_font);
    LOGFONTW lf{};
    lf.lfHeight = -Scale(hwnd, 15);
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
    g_font = CreateFontIndirectW(&lf);
    if (HWND btn = GetDlgItem(hwnd, kResetButton)) {
        SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
        SetWindowPos(btn, nullptr, Scale(hwnd, 16), Scale(hwnd, 262), Scale(hwnd, 80), Scale(hwnd, 28),
                     SWP_NOZORDER);
    }
}

void Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
    HGDIOBJ old = SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));

    const unsigned long long blocked = filter::BlockedCount() - g_blockedBase;
    std::wstring text =
        L"测试期间过滤强制开启（全局）。把鼠标放在本窗口上，轻拨滚轮一格，"
        L"再快速连续滚动几格，观察下面的计数。\n\n"
        L"ScrollGuard 拦截：" + std::to_wstring(blocked) + L" 次\n"
        L"原始输入（Raw Input，游戏读取的路径）收到：" + std::to_wstring(g_raw) + L" 次\n"
        L"普通窗口消息（WM_MOUSEWHEEL）收到：" + std::to_wstring(g_legacy) + L" 次\n\n"
        L"最近一次：" + g_lastEvent + L"\n\n"
        L"• 轻拨一格后，拦截 +1、原始输入不变：拦截对游戏有效。\n"
        L"• 轻拨一格后，拦截 +1、原始输入也 +1：原始输入绕过了拦截。";

    RECT tr{Scale(hwnd, 16), Scale(hwnd, 12), rc.right - Scale(hwnd, 16), Scale(hwnd, 254)};
    DrawTextW(dc, text.c_str(), -1, &tr, DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            CreateWindowExW(0, L"BUTTON", L"清零", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0,
                            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kResetButton)),
                            reinterpret_cast<CREATESTRUCTW*>(lParam)->hInstance, nullptr);
            LayoutFont(hwnd);
            RAWINPUTDEVICE rid{0x01, 0x02, RIDEV_INPUTSINK, hwnd};  // generic desktop / mouse
            RegisterRawInputDevices(&rid, 1, sizeof(rid));
            Reset();
            AppSetTestMode(true);
            SetTimer(hwnd, kRefreshTimer, 250, nullptr);
            return 0;
        }
        case WM_INPUT: {
            RAWINPUT ri;
            UINT size = sizeof(ri);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &ri, &size,
                                sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1) &&
                ri.header.dwType == RIM_TYPEMOUSE && (ri.data.mouse.usButtonFlags & RI_MOUSE_WHEEL)) {
                ++g_raw;
                RecordEvent(L"原始输入", static_cast<short>(ri.data.mouse.usButtonData));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        case WM_MOUSEWHEEL:
            ++g_legacy;
            RecordEvent(L"窗口消息", GET_WHEEL_DELTA_WPARAM(wParam));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == kResetButton) {
                Reset();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            const auto* r = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            LayoutFont(hwnd);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            Paint(hwnd);
            return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, kRefreshTimer);
            RAWINPUTDEVICE rid{0x01, 0x02, RIDEV_REMOVE, nullptr};
            RegisterRawInputDevices(&rid, 1, sizeof(rid));
            AppSetTestMode(false);
            if (g_font) {
                DeleteObject(g_font);
                g_font = nullptr;
            }
            g_wnd = nullptr;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

void ShowRawInputTest(HINSTANCE inst) {
    if (!g_wnd) {
        static bool registered = false;
        if (!registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = WndProc;
            wc.hInstance = inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = AppIcon(true);
            wc.hIconSm = AppIcon(false);
            wc.lpszClassName = kClass;
            registered = RegisterClassExW(&wc) != 0;
        }
        const UINT dpi = GetDpiForSystem();
        RECT r{0, 0, MulDiv(560, dpi, 96), MulDiv(306, dpi, 96)};
        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
        g_wnd = CreateWindowExW(0, kClass, L"ScrollGuard 输入测试", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
        if (!g_wnd) return;
    }
    ShowWindow(g_wnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_wnd);
}
