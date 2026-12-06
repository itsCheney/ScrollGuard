#include "icons.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

// Signed distance from (px, py) to a rounded box centred at (cx, cy).
float RoundBox(float px, float py, float cx, float cy, float hw, float hh, float r) {
    const float qx = std::fabs(px - cx) - hw + r;
    const float qy = std::fabs(py - cy) - hh + r;
    const float outside = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f));
    const float inside = std::min(std::max(qx, qy), 0.0f);
    return outside + inside - r;
}

}  // namespace

HICON CreateStateIcon(int size, COLORREF color) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color_bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!color_bmp) return nullptr;

    const float s = static_cast<float>(size);
    const float cr = GetRValue(color), cg = GetGValue(color), cb = GetBValue(color);
    auto* px = static_cast<DWORD*>(bits);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float fx = x + 0.5f, fy = y + 0.5f;
            const float body = RoundBox(fx, fy, s * 0.5f, s * 0.5f, s * 0.30f, s * 0.45f, s * 0.30f);
            const float wheel =
                RoundBox(fx, fy, s * 0.5f, s * 0.32f, s * 0.065f, s * 0.12f, s * 0.065f);
            const float ab = std::clamp(0.5f - body, 0.0f, 1.0f);
            const float aw = std::clamp(0.5f - wheel, 0.0f, 1.0f);
            const auto mix = [aw](float c) { return static_cast<DWORD>(c * (1 - aw) + 255 * aw + 0.5f); };
            const DWORD a = static_cast<DWORD>(ab * 255 + 0.5f);
            px[y * size + x] = (a << 24) | (mix(cr) << 16) | (mix(cg) << 8) | mix(cb);
        }
    }

    std::vector<BYTE> mask_bits(((size + 15) / 16) * 2 * size, 0);
    HBITMAP mask_bmp = CreateBitmap(size, size, 1, 1, mask_bits.data());

    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = color_bmp;
    ii.hbmMask = mask_bmp;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color_bmp);
    DeleteObject(mask_bmp);
    return icon;
}
