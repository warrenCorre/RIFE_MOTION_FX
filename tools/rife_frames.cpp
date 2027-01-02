// Developer tool: runs our RIFE engine on raw frames, to compare it with the rife-ncnn-vulkan command line.
// rife_frames <model folder> <width> <height> <frames.bgr> <output.bgr> <timestep>...
// The input holds tightly packed BGR frames. For each neighbouring pair, one frame per timestep is written.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <vector>

#include "worker/engine.h"

int wmain(int argc, wchar_t** argv) {
    if (argc < 7) {
        std::fputs("usage: rife_frames <model folder> <width> <height> <frames.bgr> <output.bgr> <timestep>...\n", stderr);
        return 2;
    }
    const int width = _wtoi(argv[2]), height = _wtoi(argv[3]);
    if (width < 1 || height < 1 || width > 8192 || height > 8192) return 2;
    std::vector<unsigned char> previous(size_t(width) * height * 3), next(previous.size()), result(previous.size());
    std::ifstream in(argv[4], std::ios::binary);
    std::ofstream out(argv[5], std::ios::binary);
    const auto read = [&](std::vector<unsigned char>& frame) {
        return bool(in.read(reinterpret_cast<char*>(frame.data()), std::streamsize(frame.size())));
    };

    using Clock = std::chrono::steady_clock;
    const auto msSince = [](Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    auto start = Clock::now();
    rmfx::Engine engine;
    if (const auto error = engine.load(argv[1]); !error.empty()) {
        std::fprintf(stderr, "load: %s\n", error.c_str());
        return 1;
    }
    std::printf("gpu=\"%s\" load_ms=%.0f\n", engine.gpuName().c_str(), msSince(start));
    if (!read(previous)) return 1;
    while (read(next)) {
        for (int i = 6; i < argc; ++i) {
            start = Clock::now();
            const auto error = engine.interpolate(previous.data(), next.data(), width, height,
                                                  float(std::wcstod(argv[i], nullptr)), result.data());
            if (!error.empty()) {
                std::fprintf(stderr, "interpolate: %s\n", error.c_str());
                return 1;
            }
            std::printf("timestep=%ls ms=%.0f\n", argv[i], msSince(start));
            if (!out.write(reinterpret_cast<const char*>(result.data()), std::streamsize(result.size()))) return 1;
        }
        previous.swap(next);
    }
    return 0;
}
