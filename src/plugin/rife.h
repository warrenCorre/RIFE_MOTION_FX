// RIFE for the plugin: converts OFX images, and runs the worker process shared by all uses of the effect in Resolve.
#pragma once

#include "core/image.h"

#include <functional>
#include <string>

namespace rmfx {

enum class Outcome {
    generated,
    cached,     // generated earlier from the same two pictures
    same,       // the two source pictures are equal, so the original was copied
    cancelled,  // dst is unchanged
    failed      // dst is unchanged
};
struct InterpolationResult {
    Outcome outcome;
    std::string error;  // for failed
};

// Writes the picture at `timestep` between two neighbouring source pictures into `window` of dst.
InterpolationResult interpolateImages(const ConstImage& before, const ConstImage& after, float timestep,
                                      const MutableImage& dst, const Rect& window, const std::function<bool()>& cancelled);

// Ends the worker process, if there is one, and empties the cache.
void stopWorker();

}  // namespace rmfx
