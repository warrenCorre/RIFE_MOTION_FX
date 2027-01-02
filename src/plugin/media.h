#pragma once

#include "core/media_rate.h"

#include <optional>
#include <string>

namespace rmfx {

// The frame rate in this media file, as named by the host. Empty when it cannot be read. Each file is read once per session.
std::optional<MediaRate> mediaRate(const std::string& path);

}  // namespace rmfx
