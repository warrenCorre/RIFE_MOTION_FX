#include "core/frames.h"

#include <algorithm>

namespace rmfx {
namespace {

// Calls write(out, x, y) for each pixel of `window` inside both images, and clears those outside `source`.
template <class Write>
void forEachPixel(const Rect& source, const MutableImage& dst, const Rect& window, Write write) {
    const Rect& db = dst.bounds;
    const Rect area = {std::max(window.x1, db.x1), std::max(window.y1, db.y1), std::min(window.x2, db.x2),
                       std::min(window.y2, db.y2)};
    for (int y = area.y1; y < area.y2; ++y) {
        for (int x = area.x1; x < area.x2; ++x) {
            float* out = pixelAt(dst, x, y);
            if (x < source.x1 || x >= source.x2 || y < source.y1 || y >= source.y2) {
                std::fill(out, out + kChannels, 0.0f);
            } else {
                write(out, x, y);
            }
        }
    }
}

// Not a number becomes 0.
unsigned char toByte(float value) {
    if (!(value > 0.0f)) return 0;
    return value < 1.0f ? static_cast<unsigned char>(value * 255.0f + 0.5f) : static_cast<unsigned char>(255);
}

}  // namespace

void copyPixels(const ConstImage& src, const MutableImage& dst, const Rect& window) {
    forEachPixel(src.bounds, dst, window, [&](float* out, int x, int y) {
        const float* in = pixelAt(src, x, y);
        std::copy(in, in + kChannels, out);
    });
}

void toBgr8(const ConstImage& src, unsigned char* bgr) {
    for (int y = src.bounds.y2 - 1; y >= src.bounds.y1; --y) {
        for (int x = src.bounds.x1; x < src.bounds.x2; ++x, bgr += 3) {
            const float* in = pixelAt(src, x, y);
            bgr[0] = toByte(in[2]);
            bgr[1] = toByte(in[1]);
            bgr[2] = toByte(in[0]);
        }
    }
}

void fromBgr8(const unsigned char* bgr, const ConstImage& before, const ConstImage& after, float timestep,
              const MutableImage& dst, const Rect& window) {
    const Rect& b = before.bounds;
    const std::ptrdiff_t rowBytes = static_cast<std::ptrdiff_t>(b.x2 - b.x1) * 3;
    forEachPixel(b, dst, window, [&](float* out, int x, int y) {
        const unsigned char* in = bgr + (b.y2 - 1 - y) * rowBytes + static_cast<std::ptrdiff_t>(x - b.x1) * 3;
        out[0] = static_cast<float>(in[2]) / 255.0f;
        out[1] = static_cast<float>(in[1]) / 255.0f;
        out[2] = static_cast<float>(in[0]) / 255.0f;
        const float alpha = pixelAt(before, x, y)[3];
        out[3] = alpha + (pixelAt(after, x, y)[3] - alpha) * timestep;
    });
}

}  // namespace rmfx
