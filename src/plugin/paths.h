#pragma once

#include <string>

namespace rmfx {

// A file beside the plugin in its bundle.
std::wstring bundleFile(const wchar_t* name);

// Where the log and the settings live: %LOCALAPPDATA%\RIFEMotionFX, or RMFX_DATA_DIR if set (the tests do). May be empty.
std::wstring dataFolder();

}  // namespace rmfx
