// Messages between the plugin and the worker process, over a named pipe in message mode. The worker sends one Reply with
// id 0 once the model is loaded, then one Reply per Request. After any error it reports the error and exits.
#pragma once

#include <cstddef>
#include <cstdint>

namespace rmfx::protocol {

inline constexpr std::uint32_t kMagic = 0x31584652;  // "RFX1"; change it when a message changes

// Shared memory holds the two source pictures and room for the result, in this order, each width * height * 3 bytes:
// 8-bit BGR, top row first.
struct Request {
    std::uint32_t magic;
    std::uint32_t id;
    std::int32_t width;
    std::int32_t height;
    float timestep;
    wchar_t memoryName[64];
};

struct Reply {
    std::uint32_t magic;
    std::uint32_t id;
    std::uint32_t ok;
    char error[200];
};

inline constexpr int kMaxSide = 8192;
inline constexpr long long kMaxPixels = 4096LL * 2304;  // the shared memory stays below 85 MB

inline bool validSize(int width, int height) {
    return width > 0 && height > 0 && width <= kMaxSide && height <= kMaxSide &&
           static_cast<long long>(width) * height <= kMaxPixels;
}
inline std::size_t pictureBytes(int width, int height) {
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3;
}

}  // namespace rmfx::protocol
