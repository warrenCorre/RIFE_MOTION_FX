#pragma once

#include <cstdint>

namespace rmfx {

// A time as a host gives it: `value` units of 1 / `scale` seconds.
struct HostTime {
    std::int32_t value;
    std::uint32_t scale;
};

// The output at a source position is `frame` itself when `fraction` is 0, otherwise it lies between `frame` and `frame + 1`.
struct SourcePosition {
    std::int32_t frame;
    double fraction;  // 0 <= fraction < 1
};

// Which part of the clip belongs to `now`, both counted from the start of the clip, at a constant speed.
SourcePosition sourcePosition(HostTime now, double speedPercent, double clipFps);

// The middle of a source frame. Asking for its start could return the frame before, because times are rounded.
HostTime middleOfFrame(std::int32_t frame, double clipFps);

}  // namespace rmfx
