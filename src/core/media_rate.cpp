#include "core/media_rate.h"

#include "core/timing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace rmfx {
namespace {

// Limits for damaged files. Real ones have a handful of boxes per level, and at most one table entry per frame.
constexpr int kMaxBoxes = 10000;
constexpr std::uint32_t kMaxEntries = 4'000'000;  // 32 MB; 18 hours at 60 fps

struct Span {
    std::int64_t begin, end;  // file positions
};

std::uint32_t big32(const unsigned char* p) {
    return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}

bool readAt(std::istream& file, std::int64_t position, void* to, std::size_t size) {
    file.clear();
    return file.seekg(position) && file.read(static_cast<char*>(to), static_cast<std::streamsize>(size));
}

// An MP4 file is a tree of boxes: a size, a name of four letters, then the content. Calls use(name, content) for each.
template <class Use>
void forEachBox(std::istream& file, Span in, Use use) {
    for (int i = 0; i < kMaxBoxes && in.end - in.begin >= 8; ++i) {
        unsigned char head[16];
        if (!readAt(file, in.begin, head, 8)) return;
        std::int64_t size = big32(head), headSize = 8;
        if (size == 1) {  // too long for 32 bits
            headSize = 16;
            if (in.end - in.begin < headSize || !readAt(file, in.begin, head, 16)) return;
            const std::uint64_t large = std::uint64_t{big32(head + 8)} << 32 | big32(head + 12);
            if (large > static_cast<std::uint64_t>(INT64_MAX)) return;
            size = static_cast<std::int64_t>(large);
        } else if (size == 0) {
            size = in.end - in.begin;
        }
        if (size < headSize || size > in.end - in.begin) return;
        use(reinterpret_cast<const char*>(head) + 4, Span{in.begin + headSize, in.begin + size});
        in.begin += size;
    }
}

bool is(const char* name, const char* wanted) { return std::memcmp(name, wanted, 4) == 0; }

struct Track {
    bool video = false;
    std::uint32_t ticksPerSecond = 0;
    long long frames = 0;
    double ticks = 0;
};

// The table of frame durations.
void readDurations(std::istream& file, Span box, Track& track) {
    unsigned char head[8];
    if (box.end - box.begin < 8 || !readAt(file, box.begin, head, 8)) return;
    const std::uint32_t count = big32(head + 4);
    if (count > kMaxEntries || std::int64_t{count} * 8 > box.end - box.begin - 8) return;
    std::vector<unsigned char> table(std::size_t{count} * 8);
    if (count == 0 || !readAt(file, box.begin + 8, table.data(), table.size())) return;
    for (std::size_t i = 0; i < table.size(); i += 8) {
        track.frames += big32(&table[i]);
        track.ticks += static_cast<double>(big32(&table[i])) * big32(&table[i + 4]);
    }
}

Track readTrack(std::istream& file, Span trak) {
    Track track;
    forEachBox(file, trak, [&](const char* name, Span mdia) {
        if (!is(name, "mdia")) return;
        forEachBox(file, mdia, [&](const char* part, Span box) {
            unsigned char data[24];
            if (is(part, "mdhd") && box.end - box.begin >= 24 && readAt(file, box.begin, data, 24)) {
                track.ticksPerSecond = big32(data + (data[0] == 1 ? 20 : 12));
            } else if (is(part, "hdlr") && box.end - box.begin >= 12 && readAt(file, box.begin, data, 12)) {
                track.video = std::memcmp(data + 8, "vide", 4) == 0;
            } else if (is(part, "minf")) {
                forEachBox(file, box, [&](const char* inner, Span stbl) {
                    if (!is(inner, "stbl")) return;
                    forEachBox(file, stbl, [&](const char* table, Span stts) {
                        if (is(table, "stts")) readDurations(file, stts, track);
                    });
                });
            }
        });
    });
    return track;
}

}  // namespace

bool readMediaRate(std::istream& file, MediaRate& rate) {
    file.clear();
    if (!file.seekg(0, std::ios::end)) return false;
    const std::int64_t size = file.tellg();
    Track best;  // the longest: a cover picture is a video track of one frame
    forEachBox(file, {0, size}, [&](const char* name, Span moov) {
        if (!is(name, "moov")) return;
        forEachBox(file, moov, [&](const char* part, Span trak) {
            if (!is(part, "trak")) return;
            const Track track = readTrack(file, trak);
            if (track.video && track.ticksPerSecond > 0 && track.ticks > 0 && track.frames > best.frames) best = track;
        });
    });
    if (best.frames < 2) return false;
    rate = {best.frames, static_cast<double>(best.frames) * best.ticksPerSecond / best.ticks};
    return rate.averageFps >= 1.0 && rate.averageFps <= 1000.0;
}

double chooseClipRate(const MediaRate& media, double speedPercent, double timelineFps, double rangeFrames) {
    const double average = media.averageFps;
    const auto distance = [&](double fps) { return std::abs(fps / average - 1.0); };
    // A phone that aims at 28 fps can drop to an average of 26.9 in the dark. [Measured]
    std::vector<double> rates = {24000.0 / 1001, 30000.0 / 1001, 48000.0 / 1001, 60000.0 / 1001, 120000.0 / 1001, 240000.0 / 1001};
    for (double fps = std::ceil(average * 0.9); fps <= average * 1.1; ++fps) rates.push_back(fps);
    const double nearest = *std::min_element(rates.begin(), rates.end(),
                                             [&](double a, double b) { return distance(a) < distance(b); });
    if (distance(nearest) < 0.00005) return nearest;  // an even clip

    // Resolve rounds the length down. Among the rates that explain it equally well, the likeliest wins: a round number very
    // close to the average, then the average, then other round numbers.
    const auto unlikely = [&](double fps) { return fps == average ? 0.001 : distance(fps); };
    const auto misfit = [&](double fps) {
        const double step = sourceStep(speedPercent, fps, timelineFps);
        if (!(rangeFrames > 0.0 && step > 0.0)) return 0.0;
        const double rest = static_cast<double>(media.frames) / step - rangeFrames;
        return std::max({0.0, -rest - 0.01, rest - 1.01});
    };
    double best = average;
    for (const double fps : rates) {
        if (distance(fps) > 0.1) continue;
        const double a = misfit(fps), b = misfit(best);
        if (a < b || (a == b && unlikely(fps) < unlikely(best))) best = fps;
    }
    return best;
}

}  // namespace rmfx
