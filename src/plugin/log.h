#pragma once

namespace rmfx {

// Writes one line, with the time in ms and the thread, to <data folder>\ae_probe_<date>_<process>.log. Never fails visibly.
void logLine(const char* format, ...);

}  // namespace rmfx
