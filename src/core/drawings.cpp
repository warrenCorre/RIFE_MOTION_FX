#include "core/drawings.h"

#include <emmintrin.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace rmfx {
namespace {

constexpr double kThumbnailPixels = 480.0 * 270.0;
constexpr int kBlock = 16;
constexpr int kShift = 3;  // about 12 pixels at 1080p

// The limits below were chosen on TV anime: 1,900 frames of an episode and a 96-frame clip with a slow camera move.
// See "Held drawings" in docs/ARCHITECTURE.md.
constexpr float kStill = 2.5f;      // below this: noise
constexpr float kMoving = 16.0f;    // above this: always a new drawing
constexpr float kQuiet = 0.5f;      // a held step changes less than this part of the larger step next to it
constexpr float kAsQuiet = 1.25f;   // or about as little as a held step next to it
constexpr float kCut = 28.0f;       // the typical block differs this much; the fastest action measured reached 26
constexpr float kDarkContrast = 16.0f, kDarkCut = 0.45f, kDarkLeast = 4.0f;  // dark shots differ less
constexpr int kLongest = 4;         // longest movement, in source frames

int stride(const Thumbnail& t) { return t.width + 2 * kShift; }

float clipped(float value) { return value > 0.0f ? std::min(value, 1.0f) : 0.0f; }  // not a number becomes 0

// The smallest mean difference between a block of `a` and the same place in `b`, shifted a little.
float blockDifference(const unsigned char* a, const unsigned char* b, int rowBytes) {
    int best = 255 * kBlock * kBlock;
    for (int dy = -kShift; dy <= kShift; ++dy) {
        for (int dx = -kShift; dx <= kShift; ++dx) {
            __m128i sum = _mm_setzero_si128();
            for (int y = 0; y < kBlock; ++y) {
                const auto* rowA = reinterpret_cast<const __m128i*>(a + y * rowBytes);
                const auto* rowB = reinterpret_cast<const __m128i*>(b + (y + dy) * rowBytes + dx);
                sum = _mm_add_epi64(sum, _mm_sad_epu8(_mm_loadu_si128(rowA), _mm_loadu_si128(rowB)));
            }
            best = std::min(best, _mm_cvtsi128_si32(sum) + _mm_cvtsi128_si32(_mm_srli_si128(sum, 8)));
        }
    }
    return static_cast<float>(best) / (kBlock * kBlock);
}

}  // namespace

Thumbnail makeThumbnail(const ConstImage& image) {
    const Rect& b = image.bounds;
    const int width = b.x2 - b.x1, height = b.y2 - b.y1;
    Thumbnail t;
    if (width < 1 || height < 1) return t;
    const int factor = std::max(1, static_cast<int>(std::lround(std::sqrt(width * static_cast<double>(height) / kThumbnailPixels))));
    t.width = width / factor;
    t.height = height / factor;
    if (t.width < 1 || t.height < 1) return Thumbnail();
    t.luma.resize(static_cast<size_t>(stride(t)) * static_cast<size_t>(t.height + 2 * kShift));
    std::vector<float> row(static_cast<size_t>(t.width));
    const auto line = [&](int y) { return t.luma.begin() + static_cast<std::ptrdiff_t>(y + kShift) * stride(t); };
    double sum = 0.0, squares = 0.0;
    for (int y = 0; y < t.height; ++y) {
        std::fill(row.begin(), row.end(), 0.0f);
        for (int sub = 0; sub < factor; ++sub) {
            const float* in = pixelAt(image, b.x1, b.y1 + y * factor + sub);
            for (float& cell : row) {
                for (int i = 0; i < factor; ++i, in += kChannels) {
                    cell += 0.2126f * clipped(in[0]) + 0.7152f * clipped(in[1]) + 0.0722f * clipped(in[2]);
                }
            }
        }
        const auto out = line(y);
        for (int x = 0; x < t.width; ++x) {
            const float mean = row[static_cast<size_t>(x)] * 255.0f / static_cast<float>(factor * factor);
            out[x + kShift] = static_cast<unsigned char>(std::min(mean + 0.5f, 255.0f));
            sum += mean;
            squares += static_cast<double>(mean) * mean;
        }
        std::fill(out, out + kShift, out[kShift]);
        std::fill(out + kShift + t.width, out + stride(t), out[kShift + t.width - 1]);
    }
    for (int i = 1; i <= kShift; ++i) {
        std::copy(line(0), line(0) + stride(t), line(-i));
        std::copy(line(t.height - 1), line(t.height - 1) + stride(t), line(t.height - 1 + i));
    }
    const double count = static_cast<double>(t.width) * t.height, mean = sum / count;
    t.contrast = static_cast<float>(std::sqrt(std::max(0.0, squares / count - mean * mean)));
    return t;
}

Change compareFrames(const Thumbnail& a, const Thumbnail& b) {
    if (a.width != b.width || a.height != b.height) return {0.0f, false};
    std::vector<float> blocks;
    for (int y = 0; y + kBlock <= a.height; y += kBlock) {
        for (int x = 0; x + kBlock <= a.width; x += kBlock) {
            const std::ptrdiff_t at = static_cast<std::ptrdiff_t>(y + kShift) * stride(a) + x + kShift;
            blocks.push_back(blockDifference(a.luma.data() + at, b.luma.data() + at, stride(a)));
        }
    }
    if (blocks.empty()) return {0.0f, false};
    std::sort(blocks.begin(), blocks.end());
    // The most changed hundredth: a mouth is small.
    const size_t top = std::max<size_t>(1, blocks.size() / 100);
    float amount = 0.0f;
    for (size_t i = blocks.size() - top; i < blocks.size(); ++i) amount += blocks[i];
    amount /= static_cast<float>(top);
    const float typical = blocks[blocks.size() / 2], contrast = (a.contrast + b.contrast) / 2;
    const float limit = contrast < kDarkContrast ? std::max(kDarkLeast, kDarkCut * contrast) : kCut;
    return {amount, typical > limit};
}

Span movementSpan(const std::function<Change(int)>& changeAt, int framesBefore) {
    std::optional<Change> known[kLookBack + kLookAhead];
    const auto change = [&](int i) {
        auto& entry = known[i + kLookBack];
        if (!entry) entry = changeAt(i);
        return *entry;
    };
    const auto amount = [&](int i) { return change(i).amount; };
    const auto quiet = [&](int i) {
        const float here = amount(i);
        return here < kStill || (here < kMoving && here < kQuiet * std::max(amount(i - 1), amount(i + 1)));
    };
    // Whether frame i + 1 is a new drawing. Depends only on the frames around it, so every output frame gets the same answer.
    const auto isNew = [&](int i) {
        if (change(i).cut) return true;
        const float here = amount(i);
        if (here >= kMoving) return true;
        if (quiet(i)) return false;
        return !(quiet(i - 1) && here < kAsQuiet * amount(i - 1)) && !(quiet(i + 1) && here < kAsQuiet * amount(i + 1));
    };

    int last = 0;
    while (last < kLongest && !isNew(last)) ++last;
    if (last == kLongest) return {0, 1};
    if (change(last).cut) return {0, last == 0 ? 0 : 1};
    const int to = last + 1;
    int from = 0;
    while (from > to - kLongest && from > -framesBefore && !isNew(from - 1)) --from;
    return {from, to};
}

}  // namespace rmfx
