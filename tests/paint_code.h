#pragma once
#include "core/frame_code.h"

// Draws the frame-number strip that scripts/make_test_clip.ps1 puts into the probe clip.
inline void paintFrameCode(const rmfx::MutableImage& image, int code) {
    using namespace rmfx::frame_code;
    const int width = image.bounds.x2 - image.bounds.x1;
    const int height = image.bounds.y2 - image.bounds.y1;
    bool white[kCells] = {};
    white[0] = white[kCells - 1] = true;
    int ones = 0;
    for (int i = 0; i < kBits; ++i) {
        white[1 + i] = (code >> (kBits - 1 - i)) & 1;
        ones += white[1 + i];
    }
    white[kBits + 1] = ones % 2 == 0;
    for (int y = static_cast<int>(kBottom * height); y < static_cast<int>(kTop * height + 0.999); ++y) {
        for (int cell = 0; cell < kCells; ++cell) {
            for (int x = (kFirstColumn + cell) * width / kColumns; x < (kFirstColumn + cell + 1) * width / kColumns; ++x) {
                float* p = rmfx::pixelAt(image, image.bounds.x1 + x, image.bounds.y1 + y);
                p[0] = p[1] = p[2] = white[cell] ? 1.0f : 0.0f;
                p[3] = 1.0f;
            }
        }
    }
}
