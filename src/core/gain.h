#pragma once

namespace rmfx {

// Half-open rectangle in pixels: x1 <= x < x2, y1 <= y < y2.
struct Rect {
    int x1, y1, x2, y2;
};

// A float RGBA image. `data` is the pixel at (bounds.x1, bounds.y1); rowBytes may be negative.
struct ConstImage {
    const void* data;
    int rowBytes;
    Rect bounds;
};
struct MutableImage {
    void* data;
    int rowBytes;
    Rect bounds;
};

// Writes src * gain into `window` of dst. Alpha is copied unchanged, and pixels outside src become transparent
// black. Nothing is written outside dst's bounds.
void applyGain(const ConstImage& src, const MutableImage& dst, const Rect& window, float gain);

}  // namespace rmfx
