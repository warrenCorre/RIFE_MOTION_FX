// Stands in for rife_worker.exe in tests: the same protocol, but simple arithmetic instead of RIFE, so that failures can be
// staged without a GPU. The last part of the model folder's name chooses what goes wrong.

#include "worker/serve.h"

#include <windows.h>

#include <cstring>
#include <filesystem>
#include <fstream>

namespace {

// Writes one message that is not part of the protocol.
int answerWithNonsense(const wchar_t* pipeName, size_t size) {
    const HANDLE pipe = CreateFileW(pipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    const std::string text(size, '?');
    DWORD bytes = 0;
    WriteFile(pipe, text.data(), static_cast<DWORD>(text.size()), &bytes, nullptr);
    Sleep(10000);
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    const std::filesystem::path folder = argv[2];
    const std::wstring mode = folder.filename().wstring();
    if (mode == L"nonsense") return answerWithNonsense(argv[1], 20);
    if (mode == L"long_nonsense") return answerWithNonsense(argv[1], 3000);

    const auto load = [&]() -> std::string {
        if (mode == L"no_model") return "model file missing or empty";
        if (mode == L"load_crash") TerminateProcess(GetCurrentProcess(), 3);
        if (mode == L"load_hangs") Sleep(INFINITE);
        if (mode == L"percent_sign") return "100%s sure";
        if (mode == L"slow_load") Sleep(600);
        return {};
    };
    int pictures = 0;
    const auto interpolate = [&](const unsigned char* frame0, const unsigned char* frame1, int width, int height,
                                 float timestep, unsigned char* result) -> std::string {
        ++pictures;
        if (mode == L"always_crashes") TerminateProcess(GetCurrentProcess(), 3);
        if (mode == L"hangs") Sleep(INFINITE);
        if (mode == L"slow") Sleep(600);
        if (mode == L"silent_failure") return {};
        if (mode == L"error_on_second" && pictures == 2) return "inference failed";
        for (size_t i = 0; i < static_cast<size_t>(width) * height * 3; ++i) {
            result[i] = static_cast<unsigned char>(frame0[i] + (frame1[i] - frame0[i]) * timestep + 0.5f);
        }
        std::memcpy(result, "\x01\x02\x03", 3);  // marks the first pixel, so that tests can see where it ends up
        return {};
    };
    return rmfx::serve(argv[1], load, interpolate);
}
