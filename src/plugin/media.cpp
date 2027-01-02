#include "plugin/media.h"

#include "plugin/probe.h"

#include <windows.h>

#include <fstream>
#include <map>
#include <mutex>

namespace rmfx {
namespace {

std::wstring wide(const std::string& text, UINT codePage, DWORD flags) {
    const int size = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(codePage, flags, text.data(), size, nullptr, 0);
    std::wstring result(static_cast<size_t>(length > 0 ? length : 0), L'\0');
    if (length > 0) MultiByteToWideChar(codePage, flags, text.data(), size, result.data(), length);
    return result;
}

}  // namespace

std::optional<MediaRate> mediaRate(const std::string& path) {
    static std::mutex mutex;
    static std::map<std::string, std::optional<MediaRate>> known;
    if (path.empty()) return {};
    const std::lock_guard<std::mutex> lock(mutex);
    if (const auto it = known.find(path); it != known.end()) return it->second;

    const double start = probe::milliseconds();
    std::wstring name = wide(path, CP_UTF8, MB_ERR_INVALID_CHARS);
    if (name.empty()) name = wide(path, CP_ACP, 0);
    std::ifstream file(name.c_str(), std::ios::binary);
    const bool opened = static_cast<bool>(file);
    MediaRate rate = {};
    const bool read = opened && readMediaRate(file, rate);
    probe::Line("media").add("opened", opened).add("read", read).add("frames", rate.frames).add("average_fps", rate.averageFps)
        .add("read_ms", probe::milliseconds() - start);
    const std::optional<MediaRate> result = read ? std::optional<MediaRate>(rate) : std::nullopt;
    if (opened) known[path] = result;  // a missing file may come back
    return result;
}

}  // namespace rmfx
