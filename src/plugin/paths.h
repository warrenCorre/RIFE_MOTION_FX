#pragma once

#include <string>

namespace rmfx {

// A file in the folder of the plugin, or of the program this is linked into.
std::wstring bundleFile(const wchar_t* name);

// Where the log and the settings live: %LOCALAPPDATA%\RIFEMotionFX, or RMFX_DATA_DIR if set (the tests do). May be empty.
std::wstring dataFolder();

}  // namespace rmfx
