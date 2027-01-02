#include "plugin/paths.h"

#include <windows.h>

namespace rmfx {
namespace {

std::wstring environment(const wchar_t* name) {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(name, buffer, MAX_PATH);
    return length > 0 && length < MAX_PATH ? buffer : L"";
}

}  // namespace

std::wstring bundleFile(const wchar_t* name) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&bundleFile), &module);
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    if (!length || length == MAX_PATH) return L"";
    const std::wstring full = path;
    return full.substr(0, full.find_last_of(L'\\') + 1) + name;
}

std::wstring dataFolder() {
    std::wstring folder = environment(L"RMFX_DATA_DIR");
    if (!folder.empty()) return folder;
    folder = environment(L"LOCALAPPDATA");
    return folder.empty() ? folder : folder + L"\\RIFEMotionFX";
}

}  // namespace rmfx
