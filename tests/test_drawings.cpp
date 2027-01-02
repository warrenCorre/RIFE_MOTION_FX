#include "check.h"
#include "core/drawings.h"

#include <cstdint>
#include <functional>

using rmfx::Change;
using rmfx::compareFrames;
using rmfx::makeThumbnail;
using rmfx::movementSpan;
using rmfx::Span;

namespace {

// ---- Which frames a movement joins ---------------------------------------------------------------------------------

// The span for the time after `frame`, in frame numbers of the clip. `amounts[i]` is the change from frame i to i + 1;
// a negative one is a cut. Outside the clip the host repeats its first and last frame.
Span spanAt(const std::vector<float>& amounts, int frame) {
    const Span s = movementSpan(
        [&](int i) {
            CHECK(i >= -rmfx::kLookBack && i + 1 <= rmfx::kLookAhead);
            const int at = frame + i;
            if (at < 0 || at >= static_cast<int>(amounts.size())) return Change{0.0f, false};
            const float a = amounts[static_cast<size_t>(at)];
            return Change{a < 0 ? -a : a, a < 0};
        },
        frame);
    return {frame + s.from, frame + s.to};
}
bool is(Span s, int from, int to) { return s.from == from && s.to == to; }

// Real measurements: a held face with changing mouth while the camera drifts.
void heldDrawings() {
    const std::vector<float> amounts = {0.9f, 71, 1.6f, 1.6f, 20, 1.8f, 2.3f, 19.5f, 2.1f, 15, 3.2f, 65, 4, 3.9f, 45, 4.4f, 4.7f, 31,
                                        5.2f, 6.1f, 21, 7.4f, 7.6f, 28, 5, 1.5f, 22, 2.3f, 12.5f, 44, 66, 84, 81, 47, 26, 89, 1.3f, 2.3f, 56};
    const int starts[] = {2, 5, 8, 10, 12, 15, 18, 21, 24, 27, 30, 31, 32, 33, 34, 35, 36, 39};
    for (size_t k = 0; k + 1 < std::size(starts); ++k) {
        for (int f = starts[k]; f < starts[k + 1]; ++f) CHECK(is(spanAt(amounts, f), starts[k], starts[k + 1]));
    }
    CHECK(is(spanAt(amounts, 0), 0, 2) && is(spanAt(amounts, 1), 0, 2));  // the clip starts inside a drawing
    CHECK(is(spanAt(amounts, 39), 39, 40));                               // the last frame
}

// A strong camera drift next to new drawings, also from a real scene.
void noisyHolds() {
    const std::vector<float> amounts = {50, 13, 13, 60, 13, 13, 66, 12, 12, 57, 13, 13, 41, 13, 14, 30, 13, 0.2f, 126};
    for (int f = 1; f < 16; ++f) CHECK(is(spanAt(amounts, f), (f - 1) / 3 * 3 + 1, (f - 1) / 3 * 3 + 4));
}

// Every frame is new, in fast action or a plain camera move: nothing to change.
void newFramesEveryTime() {
    const std::vector<float> fast(20, 90.0f), slow(20, 12.0f);
    for (int f = 0; f < 20; ++f) CHECK(is(spanAt(fast, f), f, f + 1) && is(spanAt(slow, f), f, f + 1));
}

// A long hold stays still, and the movement takes the last four frames.
void longHolds() {
    std::vector<float> amounts(20, 0.2f);
    amounts[11] = 40;
    for (int f = 0; f < 8; ++f) CHECK(is(spanAt(amounts, f), f, f + 1));
    for (int f = 8; f < 12; ++f) CHECK(is(spanAt(amounts, f), 8, 12));
    for (int f = 12; f < 20; ++f) CHECK(is(spanAt(amounts, f), f, f + 1));
}

void cuts() {
    const std::vector<float> amounts = {0.2f, 30, 0.2f, 0.2f, -150, 0.3f, 40, 0.3f, 40, -90, -90, 30};
    CHECK(is(spanAt(amounts, 2), 2, 3) && is(spanAt(amounts, 3), 3, 4));  // the drawing before the cut stays
    CHECK(is(spanAt(amounts, 4), 4, 4));                                  // and is shown until the cut
    CHECK(is(spanAt(amounts, 5), 5, 7) && is(spanAt(amounts, 6), 5, 7));  // never reaches back over the cut
    CHECK(is(spanAt(amounts, 9), 9, 9) && is(spanAt(amounts, 10), 10, 10) && is(spanAt(amounts, 11), 11, 12));
}

// ---- How much a picture changed --------------------------------------------------------------------------------------

using Shade = std::function<float(int, int)>;  // brightness at a pixel, 0 to 1

rmfx::Thumbnail thumbnail(const Shade& shade, int width = 960, int height = 540) {
    std::vector<float> pixels(static_cast<size_t>(width * height) * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float* p = &pixels[static_cast<size_t>(y * width + x) * 4];
            p[0] = p[1] = p[2] = shade(x, y);
        }
    }
    return makeThumbnail({pixels.data(), width * 16, {0, 0, width, height}});
}

// Uneven patches of 24 pixels.
float scene(int x, int y, unsigned seed = 1) {
    std::uint32_t h = static_cast<std::uint32_t>((x + 2400) / 24 * 73 + (y + 2400) / 24 * 1009) * 2654435761u + seed * 40503u;
    h ^= h >> 15;
    h *= 2246822519u;
    return static_cast<float>(h >> 24) / 255.0f;
}

void comparison() {
    const auto still = thumbnail([](int x, int y) { return scene(x, y); });
    CHECK(still.width == 480 && still.height == 270 && still.contrast > 50);
    CHECK(compareFrames(still, still).amount == 0.0f);

    const auto noisy = thumbnail([](int x, int y) { return scene(x, y) + ((x * 7 + y * 13) % 5 - 2) * 0.01f; });
    CHECK(compareFrames(still, noisy).amount < 2.0f);

    const auto drifted = compareFrames(still, thumbnail([](int x, int y) { return scene(x + 4, y - 2); }));
    CHECK(drifted.amount < 5.0f && !drifted.cut);

    const auto mouth = [](int x, int y) { return x >= 400 && x < 480 && y >= 300 && y < 340; };
    const auto spoke = compareFrames(still, thumbnail([&](int x, int y) { return mouth(x, y) ? 0.1f : scene(x + 4, y - 2); }));
    CHECK(spoke.amount > 16.0f && !spoke.cut);

    CHECK(compareFrames(still, thumbnail([](int x, int y) { return scene(x, y, 9); })).cut);
    const auto dark = thumbnail([](int x, int y) { return 0.1f * scene(x, y); });
    CHECK(dark.contrast < 16 && compareFrames(dark, thumbnail([](int x, int y) { return 0.1f * scene(x, y, 9); })).cut);
    CHECK(!compareFrames(dark, thumbnail([](int x, int y) { return 0.1f * scene(x + 4, y); })).cut);
}

// Rows from bottom to top, padded rows, values outside 0 to 1, and sizes that do not divide evenly.
void unusualImages() {
    const auto hd = thumbnail([](int x, int y) { return scene(x / 2, y / 2); }, 1920, 1080);
    CHECK(hd.width == 480 && hd.height == 270);
    CHECK(compareFrames(hd, thumbnail([](int x, int y) { return scene(x, y); })).amount < 1.0f);
    CHECK(thumbnail([](int, int) { return 0.5f; }, 1079, 1919).width == 269);
    const auto wild = thumbnail([](int x, int) { return x % 2 ? 7.0f : -3.0f; }, 100, 50);
    CHECK(wild.width == 100 && wild.contrast > 127);
    const auto tiny = thumbnail([](int, int) { return 1.0f; }, 6, 4);
    CHECK(compareFrames(tiny, thumbnail([](int, int) { return 0.0f; }, 6, 4)).amount == 0.0f);
    CHECK(compareFrames(tiny, wild).amount == 0.0f && !compareFrames(tiny, wild).cut);
    CHECK(makeThumbnail({nullptr, 0, {0, 0, 0, 0}}).width == 0);
}

}  // namespace

int main() {
    heldDrawings();
    noisyHolds();
    newFramesEveryTime();
    longHolds();
    cuts();
    comparison();
    unusualImages();
    std::printf("drawings: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
