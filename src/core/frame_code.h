#pragma once

#include "core/image.h"

#include <cstdint>

namespace rmfx {

// The probe clip (scripts/make_test_clip.ps1) carries its frame number as a strip of black and white cells, so
// that the plugin can tell which source frame the host really delivered. Positions are fractions of the image,
// which makes the code independent of render scale.
//
// The image is 16 columns wide; the strip uses columns 1 to 14:
//   white, 10 bits (highest first), parity, black, white
namespace frame_code {
inline constexpr int kColumns = 16;
inline constexpr int kFirstColumn = 1;
inline constexpr int kBits = 10;
inline constexpr int kCells = kBits + 4;
inline constexpr double kBottom = 40.0 / 1080.0;  // from the bottom edge
inline constexpr double kTop = 120.0 / 1080.0;
}  // namespace frame_code

inline constexpr int kNoCode = -1;       // no readable strip
inline constexpr int kBlendedCode = -2;  // the strip is a mix of different frames

int readFrameCode(const ConstImage& image);

// Hash of every eighth row. Equal images give equal values; used to see whether repeats are bit-identical.
std::uint32_t imageSignature(const ConstImage& image);

}  // namespace rmfx
