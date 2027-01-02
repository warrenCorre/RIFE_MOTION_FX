#include "check.h"
#include "core/timing.h"

#include <cmath>

using rmfx::Place;
using rmfx::placeFrame;
using rmfx::sourceStep;

namespace {

bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

void steps() {
    CHECK(sourceStep(25, 0, 24) == 0.25);
    CHECK(sourceStep(50, 30, 24) == 0.625);  // case 9 in docs/HOST_PROBE.md
    CHECK(sourceStep(50, 24, 24) == 0.5);
    CHECK(sourceStep(50, 30, 0) == 0.5);  // the host does not know its rate
    CHECK(near(sourceStep(100, 29.97, 30), 1000.0 / 1001));
    CHECK(near(sourceStep(100, 23.976, 23.976023976), 1.0));
    CHECK(near(sourceStep(100, 59.94, 23.976), 2.5));
    const double whole[] = {24, 25, 30, 50, 60, 120};
    for (const double fps : whole) CHECK(sourceStep(100, fps, 1) == fps);
}

void quarterSpeed() {
    const double expected[] = {0, 0.25, 0.5, 0.75};
    for (int t = 0; t < 2000; ++t) {
        const auto p = placeFrame(t, 0.25, t / 4);
        CHECK(p.place == (t % 4 ? Place::between : Place::onFrame) && near(p.timestep, expected[t % 4]));
    }
}

// A clip that runs at the entered speed must pass everywhere, and land on originals where it should.
void everySpeedFitsItself() {
    bool fits = true;
    int originals = 0;
    for (int percent = 1; percent <= 100; ++percent) {
        const double step = sourceStep(percent, 0, 24);
        for (int t = 0; t < 5000; ++t) {
            const auto p = placeFrame(t, step, t * percent / 100);  // exact whole-number arithmetic
            const bool original = t * percent % 100 == 0;
            originals += original;
            fits &= original ? p.place == Place::onFrame : p.place == Place::between && p.timestep > 0 && p.timestep < 1;
        }
    }
    CHECK(fits && originals > 0);
}

// Resolve may have rounded the other way right at a source frame.
void nearAFrame() {
    CHECK(placeFrame(100, 0.25, 24).place == Place::onNextFrame);
    CHECK(placeFrame(100.04, 0.25, 24).place == Place::onNextFrame);
    CHECK(placeFrame(99.96, 0.25, 25).place == Place::onFrame);
}

void wrongSpeeds() {
    CHECK(placeFrame(100, 0.25, 23).place == Place::wrongSpeed);
    CHECK(placeFrame(100, 0.25, 26).place == Place::wrongSpeed);
    CHECK(placeFrame(100, std::nan(""), 25).place == Place::wrongSpeed);
    int passed = 0;  // 50% entered for a clip at 25%: right only at the very start
    for (int t = 0; t < 400; ++t) passed += placeFrame(t, 0.5, t / 4).place != Place::wrongSpeed;
    CHECK(passed <= 5);
}

}  // namespace

int main() {
    steps();
    quarterSpeed();
    everySpeedFitsItself();
    nearAFrame();
    wrongSpeeds();
    std::printf("timing: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
