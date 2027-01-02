// Where a frame of a slowed clip lies between the source frames. See "Mode 1" in docs/ARCHITECTURE.md.
#pragma once

namespace rmfx {

// How many source frames one timeline frame moves. `clipFps` 0 means the same rate as the timeline.
double sourceStep(double speedPercent, double clipFps, double timelineFps);

enum class Place {
    onFrame,       // exactly on the source frame that Resolve shows
    onNextFrame,   // exactly on the one after it
    between,       // between those two, at `timestep`
    wrongSpeed     // not there at all: the clip does not run at this speed
};

struct Placement {
    Place place;
    double timestep;  // for `between`: more than 0, less than 1
};

// `time` counts slowed frames from the start of the media; `sourceFrame` is the frame Resolve shows there.
Placement placeFrame(double time, double step, int sourceFrame);

}  // namespace rmfx
