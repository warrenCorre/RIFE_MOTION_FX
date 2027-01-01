#include "core/gain.h"

#include <algorithm>

namespace rmfx {
namespace {

Rect intersect(const Rect& a, const Rect& b) {
    return {std::max(a.x1, b.x1), std::max(a.y1, b.y1), std::min(a.x2, b.x2), std::min(a.y2, b.y2)};
}

}  // namespace

void applyGain(const ConstImage& src, const MutableImage& dst, const Rect& window, float gain) {
    const Rect area = intersect(window, dst.bounds);
    const Rect& sb = src.bounds;
    for (int y = area.y1; y < area.y2; ++y) {
        for (int x = area.x1; x < area.x2; ++x) {
            float* out = pixelAt(dst, x, y);
            if (x < sb.x1 || x >= sb.x2 || y < sb.y1 || y >= sb.y2) {
                std::fill(out, out + kChannels, 0.0f);
                continue;
            }
            const float* in = pixelAt(src, x, y);
            out[0] = in[0] * gain;
            out[1] = in[1] * gain;
            out[2] = in[2] * gain;
            out[3] = in[3];
        }
    }
}

}  // namespace rmfx
