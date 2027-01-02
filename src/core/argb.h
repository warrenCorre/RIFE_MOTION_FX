#pragma once

#include <cstdint>

namespace rmfx {

// After Effects pictures: alpha, red, green, blue; top row first. White is 255, 32768 or 1.0.
enum class ArgbDepth { k8, k16, kFloat };

struct ArgbImage {
    void* data;
    int rowBytes;
    int width, height;
    int originX, originY;  // where the first pixel lies in the layer
    ArgbDepth depth;
};

// Float RGBA without gaps between rows, top row first. `out` needs width * height * 4 values.
void argbToRgba(const ArgbImage& image, float* out);

// Copies what both pictures cover and makes the rest of `to` transparent. Both must have the same depth.
void copyArgb(const ArgbImage& from, const ArgbImage& to);

// Paints an opaque rectangle, given in layer coordinates and cut off at the edges of the picture.
void fillArgb(const ArgbImage& image, int x1, int y1, int x2, int y2, bool white);

}  // namespace rmfx
