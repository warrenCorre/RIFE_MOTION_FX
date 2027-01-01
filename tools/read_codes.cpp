// Prints the frame number found in each frame of a probe video. Shows which source frames a render contains.
//   ffmpeg -i clip.mov -vf vflip -f rawvideo -pix_fmt rgba - | read_codes 1920 1080

#include "core/frame_code.h"

#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
    const int width = argc == 3 ? std::atoi(argv[1]) : 0;
    const int height = argc == 3 ? std::atoi(argv[2]) : 0;
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
        std::fprintf(stderr, "usage: read_codes <width> <height>  (raw 8-bit RGBA, bottom row first, on stdin)\n");
        return 2;
    }
    _setmode(_fileno(stdin), _O_BINARY);
    const size_t values = static_cast<size_t>(width) * static_cast<size_t>(height) * rmfx::kChannels;
    std::vector<unsigned char> bytes(values);
    std::vector<float> pixels(values);
    while (std::fread(bytes.data(), 1, values, stdin) == values) {
        for (size_t i = 0; i < values; ++i) pixels[i] = static_cast<float>(bytes[i]) / 255.0f;
        const int rowBytes = width * rmfx::kChannels * static_cast<int>(sizeof(float));
        std::printf("%d\n", rmfx::readFrameCode({pixels.data(), rowBytes, {0, 0, width, height}}));
    }
    return 0;
}
