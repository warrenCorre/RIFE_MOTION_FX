#pragma once

#include "core/image.h"

namespace rmfx {

// Writes src * gain into `window` of dst. Alpha is copied unchanged, and pixels outside src become transparent
// black. Nothing is written outside dst's bounds.
void applyGain(const ConstImage& src, const MutableImage& dst, const Rect& window, float gain);

}  // namespace rmfx
