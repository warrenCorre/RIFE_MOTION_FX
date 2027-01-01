#include "plugin/probe.h"

#include "ofxGPURender.h"
#include "ofxsSupportPrivate.h"

#include <share.h>
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace rmfx::probe {
namespace {

constexpr long long kMaxLogBytes = 50LL * 1024 * 1024;

std::mutex g_logMutex;
FILE* g_log = nullptr;
bool g_logFailed = false;
long long g_logBytes = 0;

thread_local OfxPropertySetHandle t_inArgs = nullptr;

std::wstring environment(const wchar_t* name) {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(name, buffer, MAX_PATH);
    return length > 0 && length < MAX_PATH ? buffer : L"";
}

// Called with the mutex held.
void openLog() {
    std::wstring folder = environment(L"RMFX_PROBE_DIR");  // set by the tests
    if (folder.empty()) {
        folder = environment(L"LOCALAPPDATA");
        if (folder.empty()) {
            g_logFailed = true;
            return;
        }
        folder += L"\\RIFEMotionFX";
    }
    CreateDirectoryW(folder.c_str(), nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[80];
    swprintf_s(name, L"\\probe_%04u%02u%02u_%02u%02u%02u_%lu.log", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
               t.wSecond, GetCurrentProcessId());
    g_log = _wfsopen((folder + name).c_str(), L"wb", _SH_DENYWR);  // readable while Resolve runs
    g_logFailed = g_log == nullptr;
}

void write(const std::string& line) {
    const std::lock_guard<std::mutex> lock(g_logMutex);
    if (!g_log && !g_logFailed) openLog();
    if (!g_log || g_logBytes > kMaxLogBytes) return;
    std::fwrite(line.data(), 1, line.size(), g_log);
    std::fflush(g_log);  // keep everything up to a crash
    g_logBytes += static_cast<long long>(line.size());
}

void closeLog() {
    const std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_log) std::fclose(g_log);
    g_log = nullptr;
}

template <class Get>
std::string readProp(OfxPropertySetHandle props, const char* name, Get get) {
    const OfxPropertySuiteV1* suite = OFX::Private::gPropSuite;
    int count = 0;
    if (!suite || !props || suite->propGetDimension(props, name, &count) != kOfxStatOK) return "none";
    std::ostringstream text;
    for (int i = 0; i < count; ++i) {
        if (i) text << ',';
        if (!get(*suite, i, text)) return "none";
    }
    return count ? text.str() : "empty";
}

void logHost() {
    const OfxHost* host = OFX::Private::gHost;
    if (!host) return;
    for (const char* name : {kOfxPropName, kOfxPropLabel, kOfxPropVersionLabel, kOfxImageEffectPropSupportedContexts,
                             kOfxImageEffectPropSupportedComponents, kOfxImageEffectPropSupportedPixelDepths,
                             kOfxImageEffectHostPropNativeOrigin, kOfxImageEffectPropOpenCLRenderSupported,
                             kOfxImageEffectPropCudaRenderSupported}) {
        Line("host").add("prop", name).add("value", '"' + stringProp(host->host, name) + '"');
    }
    for (const char* name :
         {kOfxPropAPIVersion, kOfxPropVersion, kOfxImageEffectHostPropIsBackground,
          kOfxImageEffectPropTemporalClipAccess, kOfxImageEffectPropSupportsTiles,
          kOfxImageEffectPropSupportsMultiResolution, kOfxImageEffectPropSetableFrameRate,
          kOfxImageEffectInstancePropSequentialRender, kOfxImageEffectPropRenderQualityDraft,
          kOfxParamHostPropMaxParameters, kOfxParamHostPropMaxPages}) {
        Line("host").add("prop", name).add("value", intProp(host->host, name));
    }
    for (const char* suite :
         {"OfxImageEffectSuite", "OfxPropertySuite", "OfxParameterSuite", "OfxMemorySuite", "OfxMultiThreadSuite",
          "OfxMessageSuite", "OfxProgressSuite", "OfxTimeLineSuite", "OfxParametricParameterSuite",
          "OfxInteractSuite", "OfxDrawSuite", "OfxOpenCLProgramSuite", "OfxImageEffectOpenGLRenderSuite"}) {
        Line line("suite");
        line.add("name", suite);
        for (int version = 1; version <= 2; ++version) {
            line.add(version == 1 ? "v1" : "v2", host->fetchSuite(host->host, suite, version) ? 1 : 0);
        }
    }
}

// File name only: the log should not spell out the user's folders.
std::string fileName(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// Routine questions such as region of definition arrive for every frame; a few of each are enough.
bool worthLogging(const std::string& action) {
    static std::mutex mutex;
    static std::map<std::string, int> counts;
    if (action == kOfxImageEffectActionRender) return false;  // the effect writes its own, fuller line
    const std::lock_guard<std::mutex> lock(mutex);
    return ++counts[action] <= 40;
}

struct Handle {
    HANDLE value = nullptr;
    ~Handle() {
        if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
};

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

// Waits for an overlapped pipe operation, cancelling it after the deadline.
bool finish(HANDLE pipe, OVERLAPPED& operation, BOOL started, DWORD& bytes) {
    constexpr DWORD kTimeoutMs = 3000;
    if (!started) {
        const DWORD error = GetLastError();
        if (error == ERROR_PIPE_CONNECTED) return true;
        if (error != ERROR_IO_PENDING) return false;
    }
    if (WaitForSingleObject(operation.hEvent, kTimeoutMs) != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &operation);
        GetOverlappedResult(pipe, &operation, &bytes, TRUE);
        return false;
    }
    return GetOverlappedResult(pipe, &operation, &bytes, FALSE) != FALSE;
}

std::string exchangeWithHelper() {
    const std::wstring program = bundleFile(L"rmfx_probe_worker.exe");
    const std::wstring pipeName = L"\\\\.\\pipe\\rmfx_probe_" + std::to_wstring(GetCurrentProcessId());
    Handle pipe{CreateNamedPipeW(pipeName.c_str(),
                                 PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                 PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 256, 256,
                                 0, nullptr)};
    if (pipe.value == INVALID_HANDLE_VALUE) return "pipe_error_" + std::to_string(GetLastError());

    STARTUPINFOW startup = {};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info = {};
    std::wstring command = L"\"" + program + L"\" " + pipeName;
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &startup, &info)) {
        return "start_error_" + std::to_string(GetLastError());
    }
    const Handle process{info.hProcess};
    const Handle thread{info.hThread};
    const Handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};

    const auto run = [&]() -> std::string {
        OVERLAPPED operation = {};
        operation.hEvent = event.value;
        DWORD bytes = 0;
        if (!finish(pipe.value, operation, ConnectNamedPipe(pipe.value, &operation), bytes)) return "no_connection";
        const char question[] = "ping";
        ResetEvent(event.value);
        if (!finish(pipe.value, operation, WriteFile(pipe.value, question, 4, nullptr, &operation), bytes)) {
            return "write_failed";
        }
        char answer[16] = {};
        ResetEvent(event.value);
        if (!finish(pipe.value, operation, ReadFile(pipe.value, answer, 15, nullptr, &operation), bytes)) {
            return "read_failed";
        }
        return std::strcmp(answer, "pong ping") == 0 ? "ok" : "wrong_answer";
    };
    const std::string result = run();
    // The helper exits by itself after answering; end it only if it hangs.
    if (WaitForSingleObject(process.value, 1000) != WAIT_OBJECT_0) {
        TerminateProcess(process.value, 1);
        return result + "_but_did_not_exit";
    }
    return result;
}

}  // namespace

Line::Line(const char* event) {
    text_ << event;
    add("ms", static_cast<long long>(milliseconds())).add("thread", GetCurrentThreadId());
}

Line::~Line() {
    try {
        write(text_.str() + "\n");
    } catch (...) {
        // Logging must never break rendering.
    }
}

std::string intProp(OfxPropertySetHandle props, const char* name) {
    return readProp(props, name, [&](const OfxPropertySuiteV1& suite, int i, std::ostringstream& text) {
        int value = 0;
        if (suite.propGetInt(props, name, i, &value) != kOfxStatOK) return false;
        text << value;
        return true;
    });
}

std::string doubleProp(OfxPropertySetHandle props, const char* name) {
    return readProp(props, name, [&](const OfxPropertySuiteV1& suite, int i, std::ostringstream& text) {
        double value = 0.0;
        if (suite.propGetDouble(props, name, i, &value) != kOfxStatOK) return false;
        text << value;
        return true;
    });
}

std::string stringProp(OfxPropertySetHandle props, const char* name) {
    return readProp(props, name, [&](const OfxPropertySuiteV1& suite, int i, std::ostringstream& text) {
        char* value = nullptr;
        if (suite.propGetString(props, name, i, &value) != kOfxStatOK || !value) return false;
        text << value;
        return true;
    });
}

OfxStatus tracedEntry(OfxPluginEntryPoint* entry, const char* action, const void* handle,
                      OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs) {
    const OfxPropertySetHandle outer = t_inArgs;  // hosts may nest actions
    t_inArgs = inArgs;
    const OfxStatus status = entry(action, handle, inArgs, outArgs);
    t_inArgs = outer;
    try {
        const std::string name = action ? action : "null";
        if (name == kOfxActionLoad) logHost();
        if (worthLogging(name)) {
            Line line("action");
            line.add("name", name).add("status", status);
            if (name == kOfxImageEffectActionDescribeInContext) {
                line.add("context", stringProp(inArgs, kOfxImageEffectPropContext));
            } else if (name == kOfxActionCreateInstance) {
                OfxPropertySetHandle props = nullptr;
                OFX::Private::gEffectSuite->getPropertySet(
                    static_cast<OfxImageEffectHandle>(const_cast<void*>(handle)), &props);
                line.add("page", stringProp(inArgs, kOfxImageEffectPropResolvePage))
                    .add("context", stringProp(props, kOfxImageEffectPropContext))
                    .add("file", '"' + fileName(stringProp(props, kOfxImageEffectPropSrcFilePath)) + '"');
            } else if (inArgs) {
                line.add("time", doubleProp(inArgs, kOfxPropTime));
                if (name == kOfxActionInstanceChanged) line.add("changed", stringProp(inArgs, kOfxPropName));
                if (name == kOfxImageEffectActionBeginSequenceRender) {
                    line.add("range", doubleProp(inArgs, kOfxImageEffectPropFrameRange))
                        .add("step", doubleProp(inArgs, kOfxImageEffectPropFrameStep))
                        .add("interactive", intProp(inArgs, kOfxPropIsInteractive));
                }
            }
        }
        if (name == kOfxActionUnload) closeLog();
    } catch (...) {
        // Logging must never change what the host sees.
    }
    return status;
}

OfxPropertySetHandle currentInArgs() { return t_inArgs; }

void checkHelperProcessOnce() {
    static std::once_flag once;
    std::call_once(once, [] {
        const double start = milliseconds();
        const std::string result = exchangeWithHelper();
        Line("helper").add("result", result).add("took_ms", milliseconds() - start);
    });
}

double milliseconds() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace rmfx::probe
