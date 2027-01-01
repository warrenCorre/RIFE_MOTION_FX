#include "check.h"
#include "core/gain.h"

#include <vector>

using rmfx::applyGain;

namespace {

constexpr int kPixelBytes = 4 * sizeof(float);

void scalesColourAndKeepsAlpha() {
    const std::vector<float> src{0.1f, 0.2f, 0.3f, 0.5f, 1.0f, -1.0f, 2.0f, 1.0f};
    std::vector<float> dst(8, 9.0f);
    const rmfx::Rect r{0, 0, 2, 1};
    applyGain({src.data(), 2 * kPixelBytes, r}, {dst.data(), 2 * kPixelBytes, r}, r, 2.0f);
    CHECK((dst == std::vector<float>{0.2f, 0.4f, 0.6f, 0.5f, 2.0f, -2.0f, 4.0f, 1.0f}));
}

void leavesRowPaddingAlone() {
    std::vector<float> src(2 * 8, 0.25f);
    std::vector<float> dst(2 * 8, 9.0f);  // two rows of one pixel plus one pixel of padding
    const rmfx::Rect r{0, 0, 1, 2};
    applyGain({src.data(), 2 * kPixelBytes, r}, {dst.data(), 2 * kPixelBytes, r}, r, 4.0f);
    CHECK(dst[0] == 1.0f && dst[8] == 1.0f);
    CHECK(dst[4] == 9.0f && dst[12] == 9.0f);
}

void acceptsNegativeRowBytes() {
    const std::vector<float> src{1, 1, 1, 1, 2, 2, 2, 1};  // stored top row first
    std::vector<float> dst(8, 0.0f);
    const rmfx::Rect r{0, 0, 1, 2};
    applyGain({src.data() + 4, -kPixelBytes, r}, {dst.data(), kPixelBytes, r}, r, 1.0f);
    CHECK(dst[0] == 2.0f && dst[4] == 1.0f);
}

void handlesOffsetAndSmallerSource() {
    const std::vector<float> src{3, 3, 3, 1};
    std::vector<float> dst(3 * 4, 9.0f);
    applyGain({src.data(), kPixelBytes, {11, 5, 12, 6}}, {dst.data(), 3 * kPixelBytes, {10, 5, 13, 6}},
              {0, 0, 100, 100}, 1.0f);
    CHECK((dst == std::vector<float>{0, 0, 0, 0, 3, 3, 3, 1, 0, 0, 0, 0}));
}

void writesOnlyInsideTheWindow() {
    const std::vector<float> src(3 * 4, 1.0f);
    std::vector<float> dst(3 * 4, 9.0f);
    const rmfx::Rect r{0, 0, 3, 1};
    applyGain({src.data(), 3 * kPixelBytes, r}, {dst.data(), 3 * kPixelBytes, r}, {1, 0, 2, 1}, 1.0f);
    CHECK(dst[0] == 9.0f && dst[4] == 1.0f && dst[8] == 9.0f);
}

}  // namespace

int main() {
    scalesColourAndKeepsAlpha();
    leavesRowPaddingAlone();
    acceptsNegativeRowBytes();
    handlesOffsetAndSmallerSource();
    writesOnlyInsideTheWindow();
    std::printf("gain: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
