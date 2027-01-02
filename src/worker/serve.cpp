#include "worker/serve.h"

#include "worker/protocol.h"

#include <windows.h>

#include <cstring>
#include <cwchar>
#include <exception>

namespace rmfx {
namespace {

// A pattern no real picture has. If it is still there afterwards, the engine failed without saying so.
unsigned char marker(std::size_t i) { return static_cast<unsigned char>(i * 31 + (i >> 8) * 17 + 7); }

std::string handle(const protocol::Request& request, DWORD bytes, const InterpolateFunction& interpolate) {
    if (bytes != sizeof request || request.magic != protocol::kMagic) return "unknown request";
    if (!protocol::validSize(request.width, request.height)) return "unsupported picture size";
    if (!(request.timestep > 0.0f && request.timestep < 1.0f)) return "timestep must be between 0 and 1";
    if (std::wmemchr(request.memoryName, L'\0', std::size(request.memoryName)) == nullptr) return "bad memory name";

    const std::size_t size = protocol::pictureBytes(request.width, request.height);
    const HANDLE memory = OpenFileMappingW(FILE_MAP_WRITE, FALSE, request.memoryName);
    if (!memory) return "cannot open the shared memory";
    // Mapping more than the memory holds fails, so this also checks its size.
    auto* pictures = static_cast<unsigned char*>(MapViewOfFile(memory, FILE_MAP_WRITE, 0, 0, size * 3));
    CloseHandle(memory);
    if (!pictures) return "cannot use the shared memory";

    unsigned char* result = pictures + size * 2;
    for (std::size_t i = 0; i < size; ++i) result[i] = marker(i);
    std::string error;
    try {
        error = interpolate(pictures, pictures + size, request.width, request.height, request.timestep, result);
    } catch (const std::exception&) {
        error = "unexpected error during inference";
    }
    if (error.empty()) {
        std::size_t i = 0;
        while (i < size && result[i] == marker(i)) ++i;
        if (i == size) error = "the engine returned no picture";
    }
    UnmapViewOfFile(pictures);
    return error;
}

bool reply(HANDLE pipe, std::uint32_t id, const std::string& error) {
    protocol::Reply message = {};
    message.magic = protocol::kMagic;
    message.id = id;
    message.ok = error.empty() ? 1 : 0;
    error.copy(message.error, sizeof message.error - 1);
    DWORD written = 0;
    return WriteFile(pipe, &message, sizeof message, &written, nullptr) != FALSE;
}

}  // namespace

int serve(const wchar_t* pipeName, const LoadFunction& load, const InterpolateFunction& interpolate) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // a crash must not open a window
    const HANDLE pipe = CreateFileW(pipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                    SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return 2;
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) return 2;

    std::string error;
    try {
        error = load();
    } catch (const std::exception&) {
        error = "unexpected error while loading the model";
    }
    bool connected = reply(pipe, 0, error);
    while (connected && error.empty()) {
        protocol::Request request = {};
        DWORD bytes = 0;
        if (!ReadFile(pipe, &request, sizeof request, &bytes, nullptr)) {
            if (GetLastError() != ERROR_MORE_DATA) break;  // the plugin has closed the pipe
            bytes = 0;
        }
        error = handle(request, bytes, interpolate);
        connected = reply(pipe, request.id, error);
    }
    CloseHandle(pipe);
    return error.empty() ? 0 : 1;
}

}  // namespace rmfx
