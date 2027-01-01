#pragma once

#include <cstddef>

namespace rmfx {

// Half-open rectangle in pixels: x1 <= x < x2, y1 <= y < y2. OFX rows run bottom-up.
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

inline constexpr int kChannels = 4;

inline std::ptrdiff_t pixelOffset(const Rect& bounds, int rowBytes, int x, int y) {
    return static_cast<std::ptrdiff_t>(y - bounds.y1) * rowBytes +
           static_cast<std::ptrdiff_t>(x - bounds.x1) * kChannels * static_cast<std::ptrdiff_t>(sizeof(float));
}

inline const float* pixelAt(const ConstImage& image, int x, int y) {
    return reinterpret_cast<const float*>(static_cast<const char*>(image.data) +
                                          pixelOffset(image.bounds, image.rowBytes, x, y));
}
inline float* pixelAt(const MutableImage& image, int x, int y) {
    return reinterpret_cast<float*>(static_cast<char*>(image.data) +
                                    pixelOffset(image.bounds, image.rowBytes, x, y));
}

}  // namespace rmfx
