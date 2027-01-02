#pragma once

#include "core/image.h"

namespace rmfx {

// Copies src into `window` of dst. Pixels outside src become transparent black. Nothing is written outside dst's bounds.
void copyPixels(const ConstImage& src, const MutableImage& dst, const Rect& window);

// Converts a whole image to what RIFE takes: tightly packed 8-bit BGR, top row first. Our images are bottom-up, so this
// flips them. Values outside 0..1 are clipped. `bgr` must hold width * height * 3 bytes.
void toBgr8(const ConstImage& src, unsigned char* bgr);

// The reverse, for a generated picture between `before` and `after`, which must have the same bounds. RIFE handles colour
// only, so alpha is mixed from the two by `timestep`. Areas are treated as in copyPixels.
void fromBgr8(const unsigned char* bgr, const ConstImage& before, const ConstImage& after, float timestep,
              const MutableImage& dst, const Rect& window);

}  // namespace rmfx
