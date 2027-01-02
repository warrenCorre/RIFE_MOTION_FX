#include "core/timing.h"

#include <cmath>

namespace rmfx {
namespace {

// This close to a source frame, the original is used: a RIFE frame could only look worse.
constexpr double kOnFrame = 0.001;
// Resolve shows a speed with two decimals but may use a more exact one, so positions near a frame can fall just outside it.
constexpr double kTolerance = 0.02;

// Hosts may report 23.976 for 24000/1001. Over a long clip that difference would add up.
double exactRate(double fps) {
    const double ntsc = std::round(fps * 1.001) * 1000.0 / 1001.0;
    return std::abs(fps - ntsc) < 0.0003 * fps ? ntsc : fps;
}

}  // namespace

double sourceStep(double speedPercent, double clipFps, double timelineFps) {
    const double speed = speedPercent / 100.0;
    return clipFps > 0.0 && timelineFps > 0.0 ? speed * exactRate(clipFps) / exactRate(timelineFps) : speed;
}

Placement placeFrame(double time, double step, int sourceFrame) {
    const double timestep = time * step - sourceFrame;
    if (!(timestep > -kTolerance && timestep < 1.0 + kTolerance)) return {Place::wrongSpeed, 0.0};
    if (timestep < kOnFrame) return {Place::onFrame, 0.0};
    if (timestep > 1.0 - kOnFrame) return {Place::onNextFrame, 0.0};
    return {Place::between, timestep};
}

}  // namespace rmfx
