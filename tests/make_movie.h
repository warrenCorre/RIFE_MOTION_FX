#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Builds the index of an MP4 file, without pictures.
inline std::string big(std::uint64_t value, int bytes = 4) {
    std::string s;
    for (int i = bytes - 1; i >= 0; --i) s += static_cast<char>(value >> (8 * i) & 0xff);
    return s;
}
inline std::string box(const std::string& name, const std::string& content) {
    return big(content.size() + 8) + name + content;
}
using Durations = std::vector<std::pair<std::uint32_t, std::uint32_t>>;  // number of frames, ticks for each
inline std::string track(const std::string& kind, std::uint32_t ticksPerSecond, const Durations& durations, bool longTimes = false) {
    std::string stts = big(0) + big(durations.size());
    for (const auto& [frames, ticks] : durations) stts += big(frames) + big(ticks);
    const std::string mdhd = longTimes ? big(1, 1) + big(0, 3) + big(0, 8) + big(0, 8) + big(ticksPerSecond) + big(0, 8) + big(0)
                                       : big(0) + big(0) + big(0) + big(ticksPerSecond) + big(0) + big(0);
    return box("trak", box("tkhd", big(0)) + box("mdia", box("mdhd", mdhd) + box("hdlr", big(0) + big(0) + kind + big(0)) +
                                                             box("minf", box("stbl", box("stsd", big(0)) + box("stts", stts)))));
}
inline std::string movie(const std::string& tracks) { return box("ftyp", "isom") + box("mdat", "pictures") + box("moov", tracks); }
