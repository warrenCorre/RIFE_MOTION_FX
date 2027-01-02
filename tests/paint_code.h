#pragma once
#include "core/frame_code.h"

// Draws the frame-number strip that scripts/make_test_clip.ps1 puts into the probe clip.
inline void paintFrameCode(const rmfx::MutableImage& image, int code) {
    using namespace rmfx::frame_code;
    const int width = image.bounds.x2 - image.bounds.x1;
    const int height = image.bounds.y2 - image.bounds.y1;
    for (int y = static_cast<int>(kBottom * height); y < static_cast<int>(kTop * height + 0.999); ++y) {
        for (int cell = 0; cell < kCells; ++cell) {
            for (int x = (kFirstColumn + cell) * width / kColumns; x < (kFirstColumn + cell + 1) * width / kColumns; ++x) {
                float* p = rmfx::pixelAt(image, image.bounds.x1 + x, image.bounds.y1 + y);
                p[0] = p[1] = p[2] = rmfx::frameCodeCell(code, cell) ? 1.0f : 0.0f;
                p[3] = 1.0f;
            }
        }
    }
}
