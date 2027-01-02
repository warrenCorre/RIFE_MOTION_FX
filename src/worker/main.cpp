// rife_worker <pipe name> <model folder>: runs RIFE for the plugin, in a process of its own. Started by the plugin.

#include "worker/engine.h"
#include "worker/serve.h"

#include <cstdlib>
#include <optional>

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    std::optional<rmfx::Engine> engine;  // starting the GPU takes time, so that happens after connecting
    const int code = rmfx::serve(
        argv[1], [&] { return engine.emplace().load(argv[2]); },
        [&](const unsigned char* frame0, const unsigned char* frame1, int width, int height, float timestep,
            unsigned char* result) { return engine->interpolate(frame0, frame1, width, height, timestep, result); });
    // After a GPU error, cleaning up could hang. Windows frees everything anyway.
    if (code != 0) std::_Exit(code);
    return 0;
}
