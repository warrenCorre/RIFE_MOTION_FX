#include "check.h"
#include "core/frames.h"

#include <cmath>
#include <limits>
#include <vector>

using rmfx::copyPixels;
using Bytes = std::vector<unsigned char>;
using Floats = std::vector<float>;

namespace {

constexpr int kPixelBytes = 4 * sizeof(float);

void copiesExactlyAndLeavesRowPaddingAlone() {
    Floats src(2 * 8, 0.3f);
    src[1] = -1.0f;  // values outside 0..1 must survive
    src[2] = 2.5f;
    Floats dst(2 * 8, 9.0f);  // two rows of one pixel plus one pixel of padding
    const rmfx::Rect r{0, 0, 1, 2};
    copyPixels({src.data(), 2 * kPixelBytes, r}, {dst.data(), 2 * kPixelBytes, r}, r);
    CHECK(dst[0] == 0.3f && dst[1] == -1.0f && dst[2] == 2.5f && dst[3] == 0.3f && dst[8] == 0.3f);
    CHECK(dst[4] == 9.0f && dst[12] == 9.0f);
}

void acceptsNegativeRowBytes() {
    const Floats src{1, 1, 1, 1, 2, 2, 2, 1};  // stored top row first
    Floats dst(8, 0.0f);
    const rmfx::Rect r{0, 0, 1, 2};
    copyPixels({src.data() + 4, -kPixelBytes, r}, {dst.data(), kPixelBytes, r}, r);
    CHECK(dst[0] == 2.0f && dst[4] == 1.0f);
}

void handlesOffsetAndSmallerSource() {
    const Floats src{3, 3, 3, 1};
    Floats dst(3 * 4, 9.0f);
    copyPixels({src.data(), kPixelBytes, {11, 5, 12, 6}}, {dst.data(), 3 * kPixelBytes, {10, 5, 13, 6}}, {0, 0, 100, 100});
    CHECK((dst == Floats{0, 0, 0, 0, 3, 3, 3, 1, 0, 0, 0, 0}));
}

void writesOnlyInsideTheWindow() {
    const Floats src(3 * 4, 1.0f);
    Floats dst(3 * 4, 9.0f);
    const rmfx::Rect r{0, 0, 3, 1};
    copyPixels({src.data(), 3 * kPixelBytes, r}, {dst.data(), 3 * kPixelBytes, r}, {1, 0, 2, 1});
    CHECK(dst[0] == 9.0f && dst[4] == 1.0f && dst[8] == 9.0f);
}

void flipsAndSwapsColours() {
    // Bottom row first: red, green; then blue, white. One pixel of padding per row.
    const Floats src{1, 0, 0, 1, 0, 1, 0, 1, 9, 9, 9, 9, 0, 0, 1, 1, 1, 1, 1, 1, 9, 9, 9, 9};
    Bytes bgr(12, 99);
    rmfx::toBgr8({src.data(), 3 * kPixelBytes, {5, 7, 7, 9}}, bgr.data());
    CHECK((bgr == Bytes{255, 0, 0, 255, 255, 255, 0, 0, 255, 0, 255, 0}));
}

void clipsAndRounds() {
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    const Floats src{-0.5f, 1.5f, nan, 1, infinity, -infinity, 127.4f / 255, 1};
    Bytes bgr(6, 99);
    rmfx::toBgr8({src.data(), 2 * kPixelBytes, {0, 0, 2, 1}}, bgr.data());
    CHECK((bgr == Bytes{0, 255, 0, 127, 0, 255}));
}

// Every 8-bit value must come back unchanged, in the right place.
void roundTrip() {
    constexpr int kWidth = 16, kHeight = 16;
    Floats src;
    for (int i = 0; i < kWidth * kHeight; ++i) {
        src.insert(src.end(), {static_cast<float>(i) / 255, static_cast<float>(255 - i) / 255, static_cast<float>(i / 2) / 255, 1});
    }
    const rmfx::ConstImage image{src.data(), kWidth * kPixelBytes, {-3, 2, kWidth - 3, kHeight + 2}};
    Bytes bgr(kWidth * kHeight * 3);
    rmfx::toBgr8(image, bgr.data());
    Floats back(src.size(), 9.0f);
    rmfx::fromBgr8(bgr.data(), image, image, 0.5f, {back.data(), image.rowBytes, image.bounds}, image.bounds);
    CHECK(back == src);
}

void mixesAlphaAndRespectsTheWindow() {
    const Floats before{0, 0, 0, 1, 0, 0, 0, 0.5f}, after{0, 0, 0, 0, 0, 0, 0, 0.5f};
    const Bytes bgr{0, 0, 255, 255, 0, 0};
    const rmfx::Rect r{0, 0, 2, 1};
    Floats dst(4 * 4, 9.0f);
    rmfx::fromBgr8(bgr.data(), {before.data(), 2 * kPixelBytes, r}, {after.data(), 2 * kPixelBytes, r}, 0.25f,
                   {dst.data(), 4 * kPixelBytes, {0, 0, 4, 1}}, {0, 0, 3, 1});
    CHECK((dst == Floats{1, 0, 0, 0.75f, 0, 0, 1, 0.5f, 0, 0, 0, 0, 9, 9, 9, 9}));
}

}  // namespace

int main() {
    copiesExactlyAndLeavesRowPaddingAlone();
    acceptsNegativeRowBytes();
    handlesOffsetAndSmallerSource();
    writesOnlyInsideTheWindow();
    flipsAndSwapsColours();
    clipsAndRounds();
    roundTrip();
    mixesAlphaAndRespectsTheWindow();
    std::printf("frames: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
