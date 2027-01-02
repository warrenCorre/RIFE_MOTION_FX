#include "plugin/log.h"

#include "plugin/paths.h"

#include <share.h>
#include <windows.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace rmfx {
namespace {
constexpr long long kMaxLogBytes = 50LL * 1024 * 1024;

FILE* openLog() {
    const std::wstring folder = dataFolder();
    if (folder.empty()) return nullptr;
    CreateDirectoryW(folder.c_str(), nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[80];
    swprintf_s(name, L"\\ae_probe_%04u%02u%02u_%02u%02u%02u_%lu.log", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
               t.wSecond, GetCurrentProcessId());
    return _wfsopen((folder + name).c_str(), L"wb", _SH_DENYWR);  // readable while the host runs
}
}  // namespace

void logLine(const char* format, ...) {
    static std::mutex mutex;
    const std::lock_guard<std::mutex> lock(mutex);
    static FILE* const file = openLog();
    static const auto start = std::chrono::steady_clock::now();
    static long long bytes = 0;
    if (!file || bytes > kMaxLogBytes) return;
    const std::chrono::duration<double, std::milli> now = std::chrono::steady_clock::now() - start;
    bytes += std::fprintf(file, "%.1f thread=%lu ", now.count(), GetCurrentThreadId());
    va_list arguments;
    va_start(arguments, format);
    bytes += std::vfprintf(file, format, arguments);
    va_end(arguments);
    std::fputc('\n', file);
    std::fflush(file);  // keep everything up to a crash
}

}  // namespace rmfx
