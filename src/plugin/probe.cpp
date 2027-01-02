#include "plugin/probe.h"

#include "plugin/paths.h"

#include "ofxGPURender.h"
#include "ofxsSupportPrivate.h"

#include <share.h>
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <map>
#include <mutex>

namespace rmfx::probe {
namespace {

constexpr long long kMaxLogBytes = 50LL * 1024 * 1024;

std::mutex g_logMutex;
FILE* g_log = nullptr;
bool g_logFailed = false;
long long g_logBytes = 0;

thread_local OfxPropertySetHandle t_inArgs = nullptr;

// Called with the mutex held.
void openLog() {
    const std::wstring folder = dataFolder();
    if (folder.empty()) {
        g_logFailed = true;
        return;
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

bool readInt(OfxPropertySetHandle props, const char* name, int& value) {
    const OfxPropertySuiteV1* suite = OFX::Private::gPropSuite;
    return suite && props && suite->propGetInt(props, name, 0, &value) == kOfxStatOK;
}

std::string readString(OfxPropertySetHandle props, const char* name) {
    const OfxPropertySuiteV1* suite = OFX::Private::gPropSuite;
    char* value = nullptr;
    return suite && props && suite->propGetString(props, name, 0, &value) == kOfxStatOK && value ? value : "";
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

double milliseconds() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace rmfx::probe
