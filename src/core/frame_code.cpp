#include "core/frame_code.h"

#include <array>
#include <cmath>
#include <cstring>

namespace rmfx {
namespace {

// Average brightness around the middle of a cell, away from edges softened by compression or scaling.
double cellLevel(const ConstImage& image, int cell) {
    using namespace frame_code;
    const double width = image.bounds.x2 - image.bounds.x1;
    const double height = image.bounds.y2 - image.bounds.y1;
    constexpr int kSamples = 5;
    double sum = 0.0;
    for (int j = 0; j < kSamples; ++j) {
        for (int i = 0; i < kSamples; ++i) {
            const double fx = 0.3 + 0.1 * i;
            const double fy = 0.3 + 0.1 * j;
            const int x = image.bounds.x1 + static_cast<int>((kFirstColumn + cell + fx) * width / kColumns);
            const int y = image.bounds.y1 + static_cast<int>((kBottom + fy * (kTop - kBottom)) * height);
            const float* p = pixelAt(image, x, y);
            sum += (static_cast<double>(p[0]) + p[1] + p[2]) / 3.0;
        }
    }
    return sum / (kSamples * kSamples);
}

}  // namespace

int readFrameCode(const ConstImage& image) {
    using namespace frame_code;
    if (!image.data || image.bounds.x2 - image.bounds.x1 < 64 || image.bounds.y2 - image.bounds.y1 < 36) {
        return kNoCode;
    }
    std::array<double, kCells> level{};
    for (int i = 0; i < kCells; ++i) level[static_cast<size_t>(i)] = cellLevel(image, i);

    const double firstWhite = level[0];
    const double lastWhite = level[kCells - 1];
    const double black = level[kCells - 2];
    const double span = firstWhite - black;
    // Written so that NaN also fails.
    if (!(span > 0.2) || !(std::abs(firstWhite - lastWhite) < 0.1 * span)) return kNoCode;

    int code = 0;
    int ones = 0;
    for (int i = 1; i <= kBits + 1; ++i) {
        const double v = (level[static_cast<size_t>(i)] - black) / span;
        const bool one = v > 0.85;
        if (!one && !(v < 0.15)) return kBlendedCode;
        ones += one ? 1 : 0;
        if (i <= kBits) code = code * 2 + (one ? 1 : 0);
    }
    return ones % 2 == 1 ? code : kNoCode;  // the parity cell makes the number of white cells odd
}

std::uint32_t imageSignature(const ConstImage& image) {
    std::uint64_t hash = 14695981039346656037ull;
    const int width = image.bounds.x2 - image.bounds.x1;
    for (int y = image.bounds.y1; y < image.bounds.y2; y += 8) {
        const char* row = reinterpret_cast<const char*>(pixelAt(image, image.bounds.x1, y));
        for (int x = 0; x < width * 2; ++x) {  // one RGBA pixel is two 64-bit words
            std::uint64_t word;
            std::memcpy(&word, row + static_cast<std::ptrdiff_t>(x) * 8, sizeof word);
            hash = (hash ^ word) * 1099511628211ull;
            hash ^= hash >> 32;
        }
    }
    return static_cast<std::uint32_t>(hash ^ (hash >> 32));
}

}  // namespace rmfx
