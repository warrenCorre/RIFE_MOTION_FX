#include "core/argb.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace rmfx {
namespace {

int bytesPerPixel(ArgbDepth depth) {
    return depth == ArgbDepth::k8 ? 4 : depth == ArgbDepth::k16 ? 8 : 16;
}

char* rowAt(const ArgbImage& image, int y) {
    return static_cast<char*>(image.data) + static_cast<std::ptrdiff_t>(y) * image.rowBytes;
}

template <class T>
void convertRow(const char* row, int width, float scale, float* out) {
    const T* in = reinterpret_cast<const T*>(row);
    for (int x = 0; x < width; ++x, in += 4, out += 4) {
        out[0] = static_cast<float>(in[1]) * scale;
        out[1] = static_cast<float>(in[2]) * scale;
        out[2] = static_cast<float>(in[3]) * scale;
        out[3] = static_cast<float>(in[0]) * scale;
    }
}

template <class T>
void fillRow(char* row, int x1, int x2, T opaque, T color) {
    T* p = reinterpret_cast<T*>(row) + static_cast<std::ptrdiff_t>(x1) * 4;
    for (int x = x1; x < x2; ++x, p += 4) {
        p[0] = opaque;
        p[1] = p[2] = p[3] = color;
    }
}

}  // namespace

void argbToRgba(const ArgbImage& image, float* out) {
    for (int y = 0; y < image.height; ++y, out += static_cast<std::ptrdiff_t>(image.width) * 4) {
        const char* row = rowAt(image, y);
        switch (image.depth) {
            case ArgbDepth::k8: convertRow<std::uint8_t>(row, image.width, 1.0f / 255.0f, out); break;
            case ArgbDepth::k16: convertRow<std::uint16_t>(row, image.width, 1.0f / 32768.0f, out); break;
            case ArgbDepth::kFloat: convertRow<float>(row, image.width, 1.0f, out); break;
        }
    }
}

void copyArgb(const ArgbImage& from, const ArgbImage& to) {
    const int pixel = bytesPerPixel(to.depth);
    const int left = std::max(from.originX, to.originX);
    const int right = std::min(from.originX + from.width, to.originX + to.width);
    for (int y = 0; y < to.height; ++y) {
        char* target = rowAt(to, y);
        std::memset(target, 0, static_cast<std::size_t>(to.width) * pixel);
        const int sourceY = y + to.originY - from.originY;
        if (sourceY < 0 || sourceY >= from.height || right <= left) continue;
        std::memcpy(target + static_cast<std::ptrdiff_t>(left - to.originX) * pixel,
                    rowAt(from, sourceY) + static_cast<std::ptrdiff_t>(left - from.originX) * pixel,
                    static_cast<std::size_t>(right - left) * pixel);
    }
}

void fillArgb(const ArgbImage& image, int x1, int y1, int x2, int y2, bool white) {
    x1 = std::max(x1 - image.originX, 0);
    x2 = std::min(x2 - image.originX, image.width);
    y1 = std::max(y1 - image.originY, 0);
    y2 = std::min(y2 - image.originY, image.height);
    for (int y = y1; y < y2; ++y) {
        char* row = rowAt(image, y);
        switch (image.depth) {
            case ArgbDepth::k8: fillRow<std::uint8_t>(row, x1, x2, 255, white ? 255 : 0); break;
            case ArgbDepth::k16: fillRow<std::uint16_t>(row, x1, x2, 32768, white ? 32768 : 0); break;
            case ArgbDepth::kFloat: fillRow<float>(row, x1, x2, 1.0f, white ? 1.0f : 0.0f); break;
        }
    }
}

}  // namespace rmfx
