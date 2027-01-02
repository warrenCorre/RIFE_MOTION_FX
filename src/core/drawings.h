// Finds held drawings. Anime shows most drawings for two or three frames, so movement between neighbouring frames comes in
// jumps. Spreading each jump over the whole time its drawing is shown makes slow motion smooth.
#pragma once

#include "core/image.h"

#include <functional>
#include <vector>

namespace rmfx {

// A small brightness picture, about 480x270, for comparing frames.
struct Thumbnail {
    int width = 0, height = 0;
    float contrast = 0.0f;             // standard deviation, 0 to 127.5
    std::vector<unsigned char> luma;   // with a border on every side, see drawings.cpp
};
Thumbnail makeThumbnail(const ConstImage& image);

struct Change {
    float amount;  // 0 to 255: how much the most changed parts differ, after allowing for a drifting camera
    bool cut;      // nearly everything changed: another shot
};
Change compareFrames(const Thumbnail& a, const Thumbnail& b);

// Frames are counted from the source frame at or just before the wanted position, which is 0.
struct Span {
    int from, to;  // draw the movement between these two; equal when the next frame is another shot
};

// Frames that movementSpan may look at.
inline constexpr int kLookBack = 5, kLookAhead = 6;

// The movement that the time between frames 0 and 1 belongs to: from the start of the drawing shown there to the start of
// the next one, but at most four frames. {0, 1} when nothing new is drawn soon. `changeAt(i)` compares frames i and i + 1.
// There are `framesBefore` frames before frame 0.
Span movementSpan(const std::function<Change(int)>& changeAt, int framesBefore);

}  // namespace rmfx
