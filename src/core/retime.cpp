#include "core/retime.h"

#include <cmath>

namespace rmfx {
namespace {
constexpr double kWholeFrame = 0.001;       // closer than this is the frame itself: host times are rounded
constexpr std::uint32_t kScale = 30000;     // 20 hours fit, and a frame at 60 fps still has 500 units
}  // namespace

SourcePosition sourcePosition(HostTime now, double speedPercent, double clipFps) {
    if (now.scale == 0 || !(clipFps > 0.0)) return {0, 0.0};
    const double position = static_cast<double>(now.value) / now.scale * (speedPercent / 100.0) * clipFps;
    const double nearest = std::round(position);
    if (std::abs(position - nearest) < kWholeFrame) return {static_cast<std::int32_t>(nearest), 0.0};
    const double frame = std::floor(position);
    return {static_cast<std::int32_t>(frame), position - frame};
}

HostTime middleOfFrame(std::int32_t frame, double clipFps) {
    return {static_cast<std::int32_t>(std::lround((frame + 0.5) / clipFps * kScale)), kScale};
}

}  // namespace rmfx
