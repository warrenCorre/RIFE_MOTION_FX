// The worker's side of the protocol, separate from RIFE so that tests can put another engine behind it.
#pragma once

#include <functional>
#include <string>

namespace rmfx {

// Both return an empty string, or what went wrong.
using LoadFunction = std::function<std::string()>;
using InterpolateFunction = std::function<std::string(const unsigned char* frame0, const unsigned char* frame1, int width,
                                                      int height, float timestep, unsigned char* result)>;

// Connects to the plugin's pipe, loads, and answers requests until the plugin closes the pipe. Returns the exit code.
int serve(const wchar_t* pipeName, const LoadFunction& load, const InterpolateFunction& interpolate);

}  // namespace rmfx
