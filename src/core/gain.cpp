#include "core/gain.h"

#include <algorithm>
#include <cstddef>

namespace rmfx {
namespace {

constexpr int kChannels = 4;

Rect intersect(const Rect& a, const Rect& b) {
    return {std::max(a.x1, b.x1), std::max(a.y1, b.y1), std::min(a.x2, b.x2), std::min(a.y2, b.y2)};
}

std::ptrdiff_t byteOffset(const Rect& bounds, int rowBytes, int x, int y) {
    return static_cast<std::ptrdiff_t>(y - bounds.y1) * rowBytes +
           static_cast<std::ptrdiff_t>(x - bounds.x1) * kChannels * static_cast<std::ptrdiff_t>(sizeof(float));
}

}  // namespace

void applyGain(const ConstImage& src, const MutableImage& dst, const Rect& window, float gain) {
    const Rect area = intersect(window, dst.bounds);
    for (int y = area.y1; y < area.y2; ++y) {
        for (int x = area.x1; x < area.x2; ++x) {
            auto* out = reinterpret_cast<float*>(static_cast<char*>(dst.data) +
                                                 byteOffset(dst.bounds, dst.rowBytes, x, y));
            const Rect& sb = src.bounds;
            if (x < sb.x1 || x >= sb.x2 || y < sb.y1 || y >= sb.y2) {
                std::fill(out, out + kChannels, 0.0f);
                continue;
            }
            const auto* in = reinterpret_cast<const float*>(static_cast<const char*>(src.data) +
                                                            byteOffset(sb, src.rowBytes, x, y));
            out[0] = in[0] * gain;
            out[1] = in[1] * gain;
            out[2] = in[2] * gain;
            out[3] = in[3];
        }
    }
}

}  // namespace rmfx
