// RIFE for the plugin: converts OFX images, and runs the worker process shared by all uses of the effect in Resolve.
#pragma once

#include "client/worker_client.h"
#include "core/image.h"

#include <functional>

namespace rmfx {

// Writes the picture at `timestep` between two neighbouring source pictures into `window` of dst. dst changes on success
// only.
WorkerResult interpolateImages(const ConstImage& before, const ConstImage& after, float timestep, const MutableImage& dst,
                               const Rect& window, const std::function<bool()>& cancelled);

// Ends the worker process, if there is one.
void stopWorker();

}  // namespace rmfx
