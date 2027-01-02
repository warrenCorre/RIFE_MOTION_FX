// Runs the host-independent part of the plugin against the fake worker, which lies beside this program, mixes two pictures and
// marks the first (top left) pixel.

#include "check.h"
#include "plugin/rife.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using rmfx::Outcome;

namespace {

constexpr int kWidth = 6, kHeight = 4;
constexpr int kRowBytes = kWidth * rmfx::kChannels * static_cast<int>(sizeof(float));
constexpr rmfx::Rect kBounds = {0, 0, kWidth, kHeight};
using Pixels = std::vector<float>;

Pixels filled(float value) { return Pixels(static_cast<size_t>(kWidth) * kHeight * rmfx::kChannels, value); }

Pixels frame(int level) {
    Pixels pixels = filled(static_cast<float>(level) / 255);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 1.0f;
    return pixels;
}

// True if the picture has this level everywhere, and the mark.
bool generated(const Pixels& pixels, int level) {
    constexpr size_t kTopLeft = static_cast<size_t>(kHeight - 1) * kWidth * 4;  // the bottom row comes first
    bool good = true;
    for (size_t i = 0; i < pixels.size(); ++i) {
        const bool mark = i >= kTopLeft && i < kTopLeft + 3;  // red, green, blue are 3, 2, 1
        const int expected = mark ? 3 - static_cast<int>(i - kTopLeft) : level;
        good &= pixels[i] == (i % 4 == 3 ? 1.0f : static_cast<float>(expected) / 255);
    }
    return good;
}

void setModel(const char* folder) {
    std::ofstream(std::filesystem::path(std::getenv("RMFX_DATA_DIR")) / "model_folder.txt") << "C:\\some folder\\" << folder << "\n";
}

Pixels g_result;
std::string g_error;

Outcome between(const Pixels& before, const Pixels& after, float timestep, bool cancel = false) {
    g_result = filled(-1.0f);
    const auto result = rmfx::interpolateImages({before.data(), kRowBytes, kBounds}, {after.data(), kRowBytes, kBounds}, timestep,
                                                {g_result.data(), kRowBytes, kBounds}, kBounds, [cancel] { return cancel; });
    g_error = result.error;
    return result.outcome;
}

}  // namespace

int main() {
    std::filesystem::remove(std::filesystem::path(std::getenv("RMFX_DATA_DIR")) / "model_folder.txt");
    const Pixels a = frame(51), b = frame(151), untouched = filled(-1.0f);

    CHECK(between(a, a, 0.5f) == Outcome::same && g_result == a);  // needs no model
    CHECK(between(a, b, 0.5f) == Outcome::failed && !g_error.empty() && g_result == untouched);

    setModel("good");
    CHECK(between(a, b, 0.25f) == Outcome::generated && generated(g_result, 76));
    CHECK(between(a, b, 0.25f) == Outcome::cached && generated(g_result, 76));
    CHECK(between(a, b, 0.75f) == Outcome::generated && generated(g_result, 126));
    CHECK(between(b, a, 0.25f) == Outcome::generated && generated(g_result, 126));

    // Another size for the second picture.
    const auto sizes = rmfx::interpolateImages({a.data(), kRowBytes, kBounds}, {b.data(), kRowBytes, {0, 0, kWidth, kHeight - 1}}, 0.5f,
                                               {g_result.data(), kRowBytes, kBounds}, kBounds, [] { return false; });
    CHECK(sizes.outcome == Outcome::failed);

    setModel("always_crashes");
    CHECK(between(a, b, 0.25f) == Outcome::failed && g_result == untouched);
    setModel("percent_sign");
    CHECK(between(a, b, 0.25f) == Outcome::failed && g_error.find("100%s sure") != std::string::npos);
    CHECK(g_error.find("some folder") == std::string::npos);

    setModel("slow");
    CHECK(between(a, b, 0.25f) == Outcome::generated);
    const auto start = std::chrono::steady_clock::now();
    CHECK(between(a, b, 0.5f, true) == Outcome::cancelled && g_result == untouched);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(400));  // the slow worker needs 600
    CHECK(between(a, b, 0.5f) == Outcome::generated && generated(g_result, 101));

    rmfx::stopWorker();  // also empties the cache
    CHECK(between(a, b, 0.5f) == Outcome::generated);
    rmfx::stopWorker();
    return g_failures ? 1 : 0;
}
