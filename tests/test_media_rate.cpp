#include "check.h"
#include "core/media_rate.h"
#include "core/timing.h"
#include "make_movie.h"

#include <cmath>
#include <sstream>

using rmfx::MediaRate;

namespace {

bool read(const std::string& bytes, MediaRate& rate) {
    std::istringstream file(bytes);
    return rmfx::readMediaRate(file, rate);
}

bool reads(const std::string& bytes, long long frames, double fps) {
    MediaRate rate = {};
    return read(bytes, rate) && rate.frames == frames && std::abs(rate.averageFps - fps) < 1e-9;
}

bool refuses(const std::string& bytes) {
    MediaRate rate = {};
    return !read(bytes, rate);
}

void goodFiles() {
    CHECK(reads(movie(track("vide", 24000, {{240, 1001}})), 240, 24000.0 / 1001));
    CHECK(reads(movie(track("vide", 30, {{90, 1}}, true)), 90, 30));
    CHECK(reads(movie(track("vide", 90000, {{2, 3000}, {1, 4000}, {1, 2000}})), 4, 30));
    // Sound comes first, and a cover picture is a second video track.
    CHECK(reads(movie(track("soun", 48000, {{5000, 1024}}) + track("vide", 1, {{1, 1}}) + track("vide", 25, {{50, 1}})), 50, 25));
    // The index may come before the pictures, and the pictures may use a 64-bit length or run to the end of the file.
    const std::string index = box("moov", track("vide", 25, {{50, 1}}));
    CHECK(reads(index + big(0) + "mdat and so on", 50, 25));
    CHECK(reads(big(1) + "mdat" + big(20, 8) + "data" + index, 50, 25));
}

void badFiles() {
    CHECK(refuses(""));
    CHECK(refuses("not a movie, but long enough to look at"));
    CHECK(refuses(movie("")));
    CHECK(refuses(movie(track("soun", 48000, {{5000, 1024}}))));
    CHECK(refuses(movie(track("vide", 0, {{50, 1}}))));
    CHECK(refuses(movie(track("vide", 25, {{50, 0}}))));
    CHECK(refuses(movie(track("vide", 25, {}))));
    CHECK(refuses(big(1) + "mdat" + big(~0ULL, 8) + box("moov", track("vide", 25, {{50, 1}}))));
    std::string huge = movie(track("vide", 25, {{50, 1}}));
    huge.replace(huge.find("stts") + 8, 4, big(0xffffffff));
    CHECK(refuses(huge));
    // Cut anywhere, or with any one byte destroyed, it must neither crash nor hang.
    const std::string good = movie(track("vide", 25, {{50, 1}}));
    for (size_t i = 0; i < good.size(); ++i) CHECK(refuses(good.substr(0, i)));
    for (size_t i = 0; i < good.size(); ++i) {
        for (const int value : {0, 1, 255}) {
            std::string bad = good;
            bad[i] = static_cast<char>(value);
            MediaRate rate = {};
            if (read(bad, rate)) CHECK(rate.frames >= 2 && rate.averageFps >= 1.0 && rate.averageFps <= 1000.0);
        }
    }
}

// The length Resolve reports for a clip that it runs at `fps`.
double length(long long frames, double fps, double speed, double timeline) {
    return std::floor(static_cast<double>(frames) / rmfx::sourceStep(speed, fps, timeline) + 1e-6);
}

void choices() {
    const double ntsc24 = 24000.0 / 1001, ntsc30 = 30000.0 / 1001;
    // The phone clip of docs/SESSION_STATE.md: 257 frames, 28.0099 fps on average, and 881 frames long in Resolve.
    const MediaRate phone = {257, 23130000.0 / 825781};
    CHECK(rmfx::chooseClipRate(phone, 25, 24, 881) == 28);
    CHECK(rmfx::chooseClipRate(phone, 25, 24, 0) == 28);
    // An even clip keeps its rate whatever the length says.
    for (const double fps : {12.0, 15.0, ntsc24, 24.0, 25.0, ntsc30, 30.0, 50.0, 60000.0 / 1001, 60.0, 240.0}) {
        CHECK(rmfx::chooseClipRate({500, fps}, 25, 24, 1234) == fps);
    }
    CHECK(rmfx::chooseClipRate({500, 12.5}, 25, 24, length(500, 12.5, 25, 24)) == 12.5);
    const MediaRate dark = {163, 26.876106};
    CHECK(rmfx::chooseClipRate(dark, 25, 24, length(163, 28, 25, 24)) == 28);
    CHECK(rmfx::chooseClipRate(dark, 25, 24, length(163, 26.876106, 25, 24)) == 26.876106);
    // An uneven clip: the length shows which rate the host uses.
    for (const double average : {29.2, 29.9, 29.96, 29.99, 30.02}) {
        for (const double fps : {average, ntsc30, 30.0}) {
            for (const double speed : {10.0, 25.0, 50.0, 33.33}) {
                const MediaRate media = {9000, average};
                const double chosen = rmfx::chooseClipRate(media, speed, 24, length(9000, fps, speed, 24));
                // Two rates are as good as the same if they never lie more than one timeline frame apart.
                const double a = rmfx::sourceStep(speed, chosen, 24), b = rmfx::sourceStep(speed, fps, 24);
                CHECK(std::abs(9000 / a - 9000 / b) <= 1.02);
            }
        }
    }
}

}  // namespace

int main() {
    goodFiles();
    badFiles();
    choices();
    std::printf("media_rate: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
