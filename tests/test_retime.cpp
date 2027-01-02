#include "check.h"
#include "core/retime.h"

#include <cmath>
#include <initializer_list>

using namespace rmfx;

static bool isAt(SourcePosition p, int frame, double fraction) { return p.frame == frame && std::abs(p.fraction - fraction) < 1e-3; }

int main() {
    // 24 fps clip and composition, 1024 units per frame.
    const std::uint32_t scale = 24 * 1024;
    for (int n = 0; n < 2000; ++n) {
        CHECK(isAt(sourcePosition({n * 1024, scale}, 100, 24), n, 0));
        CHECK(isAt(sourcePosition({n * 1024, scale}, 25, 24), n / 4, (n % 4) / 4.0));
        CHECK(isAt(sourcePosition({n * 1024, scale}, 200, 24), n * 2, 0));
    }
    CHECK(isAt(sourcePosition({1024, scale}, 51, 24), 0, 0.51));
    CHECK(isAt(sourcePosition({1024, scale}, 100, 30), 1, 0.25));  // a faster clip
    CHECK(isAt(sourcePosition({1024, scale}, 100, 12), 0, 0.5));   // a slower clip
    CHECK(isAt(sourcePosition({-1024, scale}, 25, 24), -1, 0.75));
    CHECK(isAt(sourcePosition({1024, 0}, 25, 24), 0, 0));
    CHECK(isAt(sourcePosition({1024, scale}, 25, 0), 0, 0));
    // Rounded times of an NTSC rate still land on whole frames, for an hour.
    for (int n = 0; n < 86400; n += 7) {
        const HostTime time = {static_cast<std::int32_t>(std::lround(n * 1001.0 / 24000 * 23976)), 23976};
        CHECK(std::abs(sourcePosition(time, 100, 24000.0 / 1001).frame + sourcePosition(time, 100, 24000.0 / 1001).fraction - n) < 2e-3);
    }
    for (double fps : {12.0, 23.976, 24.0, 28.0099, 29.97, 60.0}) {
        for (int frame : {-2, 0, 1, 1000, 100000}) {
            const HostTime time = middleOfFrame(frame, fps);
            CHECK(std::floor(static_cast<double>(time.value) / time.scale * fps) == frame);
        }
    }
    return g_failures != 0;
}
