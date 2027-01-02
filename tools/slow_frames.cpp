// Developer tool: slows raw frames down through the picture conversion, the cache, the client and the worker beside this program.
// slow_frames <width> <height> <frames.bgr> <output.bgr> <speed in %>
// Both files hold tightly packed BGR frames. The model folder is set as for the plugin (scripts/set_model.ps1).

#include "core/frames.h"
#include "plugin/rife.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

int main(int argc, char** argv) {
    const int width = argc == 6 ? std::atoi(argv[1]) : 0, height = argc == 6 ? std::atoi(argv[2]) : 0;
    const double speed = argc == 6 ? std::atof(argv[5]) / 100 : 0;
    if (width < 1 || height < 1 || width > 8192 || height > 8192 || !(speed >= 0.01 && speed <= 1)) {
        std::fputs("usage: slow_frames <width> <height> <frames.bgr> <output.bgr> <speed in %, 1 to 100>\n", stderr);
        return 2;
    }
    const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);
    const int rowBytes = width * rmfx::kChannels * static_cast<int>(sizeof(float));
    const rmfx::Rect bounds = {0, 0, width, height};
    std::vector<unsigned char> bytes(pixels * 3);
    std::vector<std::vector<float>> frames;
    std::ifstream in(argv[3], std::ios::binary);
    while (in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        std::vector<float> frame(pixels * 4, 1.0f);
        for (size_t y = 0; y < static_cast<size_t>(height); ++y) {
            for (size_t x = 0; x < static_cast<size_t>(width); ++x) {  // bottom row first, and BGR to RGB
                const unsigned char* from = &bytes[((static_cast<size_t>(height) - 1 - y) * static_cast<size_t>(width) + x) * 3];
                for (size_t c = 0; c < 3; ++c) frame[(y * static_cast<size_t>(width) + x) * 4 + c] = static_cast<float>(from[2 - c]) / 255;
            }
        }
        frames.push_back(std::move(frame));
    }
    std::ofstream out(argv[4], std::ios::binary);
    const auto view = [&](const std::vector<float>& frame) { return rmfx::ConstImage{frame.data(), rowBytes, bounds}; };

    std::vector<float> result(pixels * 4);
    const rmfx::MutableImage target = {result.data(), rowBytes, bounds};
    const int count = static_cast<int>(static_cast<double>(frames.size()) / speed + 1e-6);
    for (int i = 0; i < count; ++i) {
        const double position = i * speed + 1e-9;
        const size_t before = static_cast<size_t>(position), after = before + 1 < frames.size() ? before + 1 : before;
        const double timestep = position - static_cast<double>(before);
        const auto start = std::chrono::steady_clock::now();
        const char* what = "original";
        if (timestep < 0.001) {
            rmfx::copyPixels(view(frames[before]), target, bounds);
        } else {
            const auto made = rmfx::interpolateImages(view(frames[before]), view(frames[after]), static_cast<float>(timestep), target,
                                                      bounds, [] { return false; });
            if (made.outcome == rmfx::Outcome::failed) {
                std::printf("failed %s\n", made.error.c_str());
                return 1;
            }
            what = made.outcome == rmfx::Outcome::generated ? "generated" : made.outcome == rmfx::Outcome::cached ? "cached" : "same";
        }
        std::printf("%s %.0f\n", what, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        rmfx::toBgr8(view(result), bytes.data());
        if (!out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return 1;
    }
    rmfx::stopWorker();
    return 0;
}
