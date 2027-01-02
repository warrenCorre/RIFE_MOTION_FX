// A minimal OFX host. It loads the built plugin and drives it through the actions a real host sends, so that
// loading, describing, controls and rendering are tested without DaVinci Resolve. It says nothing about how
// Resolve itself behaves.

#include "check.h"
#include "make_movie.h"
#include "paint_code.h"

#include "ofxCore.h"
#include "ofxImageEffect.h"
#include "ofxImageEffectExt.h"
#include "ofxMemory.h"
#include "ofxMessage.h"
#include "ofxMultiThread.h"
#include "ofxParam.h"
#include "ofxPixels.h"
#include "ofxProperty.h"

#include <windows.h>

#include <algorithm>

#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

// ---- Properties -----------------------------------------------------------------------------------------------

struct PropertySet {
    std::map<std::string, std::vector<int>> ints;
    std::map<std::string, std::vector<double>> doubles;
    std::map<std::string, std::vector<std::string>> strings;
    std::map<std::string, std::vector<void*>> pointers;
};

std::set<std::string> g_unknownProperties;  // printed when a check fails

PropertySet* props(OfxPropertySetHandle h) { return reinterpret_cast<PropertySet*>(h); }
OfxPropertySetHandle handle(PropertySet& p) { return reinterpret_cast<OfxPropertySetHandle>(&p); }

template <class Map, class Value>
OfxStatus setValue(Map& map, const char* name, int index, Value value) {
    if (index < 0) return kOfxStatErrBadIndex;
    auto& values = map[name];
    if (values.size() <= static_cast<size_t>(index)) values.resize(static_cast<size_t>(index) + 1);
    values[static_cast<size_t>(index)] = value;
    return kOfxStatOK;
}

template <class Map>
auto findValue(Map& map, const char* name, int index) -> decltype(map.begin()->second.data()) {
    const auto it = map.find(name);
    if (it == map.end() || index < 0 || static_cast<size_t>(index) >= it->second.size()) {
        g_unknownProperties.insert(name);
        return nullptr;
    }
    return &it->second[static_cast<size_t>(index)];
}

OfxStatus setPointer(OfxPropertySetHandle h, const char* n, int i, void* v) {
    return setValue(props(h)->pointers, n, i, v);
}
OfxStatus setString(OfxPropertySetHandle h, const char* n, int i, const char* v) {
    return setValue(props(h)->strings, n, i, std::string(v ? v : ""));
}
OfxStatus setDouble(OfxPropertySetHandle h, const char* n, int i, double v) {
    return setValue(props(h)->doubles, n, i, v);
}
OfxStatus setInt(OfxPropertySetHandle h, const char* n, int i, int v) { return setValue(props(h)->ints, n, i, v); }

OfxStatus getPointer(OfxPropertySetHandle h, const char* n, int i, void** v) {
    auto* p = findValue(props(h)->pointers, n, i);
    *v = p ? *p : nullptr;
    return p ? kOfxStatOK : kOfxStatErrUnknown;
}
OfxStatus getString(OfxPropertySetHandle h, const char* n, int i, char** v) {
    auto* p = findValue(props(h)->strings, n, i);
    *v = p ? p->data() : nullptr;
    return p ? kOfxStatOK : kOfxStatErrUnknown;
}
OfxStatus getDouble(OfxPropertySetHandle h, const char* n, int i, double* v) {
    auto* p = findValue(props(h)->doubles, n, i);
    *v = p ? *p : 0.0;
    return p ? kOfxStatOK : kOfxStatErrUnknown;
}
OfxStatus getInt(OfxPropertySetHandle h, const char* n, int i, int* v) {
    auto* p = findValue(props(h)->ints, n, i);
    *v = p ? *p : 0;
    return p ? kOfxStatOK : kOfxStatErrUnknown;
}

template <class T, OfxStatus (*One)(OfxPropertySetHandle, const char*, int, T)>
OfxStatus setMany(OfxPropertySetHandle h, const char* n, int count, const T* v) {
    OfxStatus status = kOfxStatOK;
    for (int i = 0; i < count && status == kOfxStatOK; ++i) status = One(h, n, i, v[i]);
    return status;
}
template <class T, OfxStatus (*One)(OfxPropertySetHandle, const char*, int, T*)>
OfxStatus getMany(OfxPropertySetHandle h, const char* n, int count, T* v) {
    OfxStatus status = kOfxStatOK;
    for (int i = 0; i < count && status == kOfxStatOK; ++i) status = One(h, n, i, &v[i]);
    return status;
}

OfxStatus resetProperty(OfxPropertySetHandle, const char*) { return kOfxStatOK; }
OfxStatus getDimension(OfxPropertySetHandle h, const char* n, int* count) {
    const PropertySet& p = *props(h);
    size_t size = 0;
    if (const auto it = p.ints.find(n); it != p.ints.end()) size = it->second.size();
    else if (const auto d = p.doubles.find(n); d != p.doubles.end()) size = d->second.size();
    else if (const auto s = p.strings.find(n); s != p.strings.end()) size = s->second.size();
    else if (const auto q = p.pointers.find(n); q != p.pointers.end()) size = q->second.size();
    else {
        g_unknownProperties.insert(n);
        *count = 0;
        return kOfxStatErrUnknown;
    }
    *count = static_cast<int>(size);
    return kOfxStatOK;
}

OfxPropertySuiteV1 g_propertySuite = {
    setPointer, setString, setDouble, setInt,
    setMany<void*, setPointer>, setMany<const char*, setString>, setMany<double, setDouble>, setMany<int, setInt>,
    getPointer, getString, getDouble, getInt,
    getMany<void*, getPointer>, getMany<char*, getString>, getMany<double, getDouble>, getMany<int, getInt>,
    resetProperty, getDimension};

// ---- Effects, clips, images and parameters ----------------------------------------------------------------------

struct Param {
    PropertySet props;
    double value = 0.0;
};

struct Frame {
    std::vector<float> pixels;
    PropertySet props;
};

struct Clip {
    PropertySet props;
    Frame* frame = nullptr;  // null: the host has no image to give
    std::vector<Frame*> media;  // when not empty, the source frames of a clip whose speed was changed
    double renderTime = 0.0;    // the frame being rendered, and the source frame Resolve shows there
    int srcFrame = 0;
};

struct Effect {
    PropertySet props;
    PropertySet paramSetProps;
    std::map<std::string, Param> params;
    std::map<std::string, Clip> clips;
};

int g_imagesOut = 0;  // fetched minus released

Effect* effect(OfxImageEffectHandle h) { return reinterpret_cast<Effect*>(h); }
OfxImageEffectHandle handle(Effect& e) { return reinterpret_cast<OfxImageEffectHandle>(&e); }

OfxStatus effectProps(OfxImageEffectHandle h, OfxPropertySetHandle* out) {
    *out = handle(effect(h)->props);
    return kOfxStatOK;
}
OfxStatus effectParamSet(OfxImageEffectHandle h, OfxParamSetHandle* out) {
    *out = reinterpret_cast<OfxParamSetHandle>(h);
    return kOfxStatOK;
}
OfxStatus clipDefine(OfxImageEffectHandle h, const char* name, OfxPropertySetHandle* out) {
    Clip& clip = effect(h)->clips[name];
    setString(handle(clip.props), kOfxPropName, 0, name);
    clip.props.strings[kOfxImageEffectPropSupportedComponents];  // hosts declare this list empty
    *out = handle(clip.props);
    return kOfxStatOK;
}
OfxStatus clipGetHandle(OfxImageEffectHandle h, const char* name, OfxImageClipHandle* out,
                        OfxPropertySetHandle* outProps) {
    const auto it = effect(h)->clips.find(name);
    if (it == effect(h)->clips.end()) return kOfxStatErrUnknown;
    *out = reinterpret_cast<OfxImageClipHandle>(&it->second);
    if (outProps) *outProps = handle(it->second.props);
    return kOfxStatOK;
}
OfxStatus clipProps(OfxImageClipHandle h, OfxPropertySetHandle* out) {
    *out = handle(reinterpret_cast<Clip*>(h)->props);
    return kOfxStatOK;
}
OfxStatus clipGetImage(OfxImageClipHandle h, OfxTime time, const OfxRectD*, OfxPropertySetHandle* out) {
    const Clip& clip = *reinterpret_cast<Clip*>(h);
    Frame* frame = clip.frame;
    if (!clip.media.empty()) {
        // Measured in Resolve (docs/HOST_PROBE.md): other times step through the source, not through the slowed clip,
        // and the first or last frame repeats beyond the ends of the media.
        const double index = clip.srcFrame + std::floor(time - clip.renderTime);
        frame = clip.media[static_cast<size_t>(std::clamp(index, 0.0, static_cast<double>(clip.media.size() - 1)))];
    }
    if (!frame) return kOfxStatFailed;
    ++g_imagesOut;
    *out = handle(frame->props);
    return kOfxStatOK;
}
OfxStatus clipReleaseImage(OfxPropertySetHandle) {
    --g_imagesOut;
    return kOfxStatOK;
}
OfxStatus clipGetRod(OfxImageClipHandle, OfxTime, OfxRectD*) { return kOfxStatFailed; }
int g_abort = 0;
int abortRender(OfxImageEffectHandle) { return g_abort; }
OfxStatus imageMemoryAlloc(OfxImageEffectHandle, size_t, OfxImageMemoryHandle*) { return kOfxStatErrMemory; }
OfxStatus imageMemoryFree(OfxImageMemoryHandle) { return kOfxStatErrBadHandle; }
OfxStatus imageMemoryLock(OfxImageMemoryHandle, void**) { return kOfxStatErrBadHandle; }
OfxStatus imageMemoryUnlock(OfxImageMemoryHandle) { return kOfxStatErrBadHandle; }

OfxImageEffectSuiteV1 g_effectSuite = {
    effectProps, effectParamSet, clipDefine, clipGetHandle, clipProps, clipGetImage, clipReleaseImage,
    clipGetRod, abortRender, imageMemoryAlloc, imageMemoryFree, imageMemoryLock, imageMemoryUnlock};

Effect* owner(OfxParamSetHandle h) { return reinterpret_cast<Effect*>(h); }
Param* param(OfxParamHandle h) { return reinterpret_cast<Param*>(h); }

OfxStatus paramDefine(OfxParamSetHandle h, const char* type, const char* name, OfxPropertySetHandle* out) {
    Param& p = owner(h)->params[name];
    setString(handle(p.props), kOfxParamPropType, 0, type);
    setString(handle(p.props), kOfxPropType, 0, kOfxTypeParameter);
    setString(handle(p.props), kOfxPropName, 0, name);
    if (std::strcmp(type, kOfxParamTypePage) == 0) p.props.strings[kOfxParamPropPageChild];
    if (std::strcmp(type, kOfxParamTypeChoice) == 0) p.props.strings[kOfxParamPropChoiceOption];
    if (out) *out = handle(p.props);
    return kOfxStatOK;
}
OfxStatus paramGetHandle(OfxParamSetHandle h, const char* name, OfxParamHandle* out, OfxPropertySetHandle* outProps) {
    const auto it = owner(h)->params.find(name);
    if (it == owner(h)->params.end()) return kOfxStatErrUnknown;
    *out = reinterpret_cast<OfxParamHandle>(&it->second);
    if (outProps) *outProps = handle(it->second.props);
    return kOfxStatOK;
}
OfxStatus paramSetProps(OfxParamSetHandle h, OfxPropertySetHandle* out) {
    *out = handle(owner(h)->paramSetProps);
    return kOfxStatOK;
}
OfxStatus paramProps(OfxParamHandle h, OfxPropertySetHandle* out) {
    *out = handle(param(h)->props);
    return kOfxStatOK;
}
// Only double, integer, choice and boolean parameters exist so far.
OfxStatus readParam(Param& p, va_list args) {
    const std::string& type = p.props.strings[kOfxParamPropType].at(0);
    if (type == kOfxParamTypeInteger || type == kOfxParamTypeChoice || type == kOfxParamTypeBoolean) {
        *va_arg(args, int*) = static_cast<int>(p.value);
    } else {
        *va_arg(args, double*) = p.value;
    }
    return kOfxStatOK;
}
OfxStatus paramGetValue(OfxParamHandle h, ...) {
    va_list args;
    va_start(args, h);
    const OfxStatus status = readParam(*param(h), args);
    va_end(args);
    return status;
}
OfxStatus paramGetValueAtTime(OfxParamHandle h, OfxTime time, ...) {
    va_list args;
    va_start(args, time);
    const OfxStatus status = readParam(*param(h), args);
    va_end(args);
    return status;
}
OfxStatus paramUnsupported(OfxParamHandle, ...) { return kOfxStatErrUnsupported; }
OfxStatus paramUnsupportedAtTime(OfxParamHandle, OfxTime, ...) { return kOfxStatErrUnsupported; }
OfxStatus paramIntegral(OfxParamHandle, OfxTime, OfxTime, ...) { return kOfxStatErrUnsupported; }
OfxStatus paramNumKeys(OfxParamHandle, unsigned int* n) {
    *n = 0;
    return kOfxStatOK;
}
OfxStatus paramKeyTime(OfxParamHandle, unsigned int, OfxTime*) { return kOfxStatErrBadIndex; }
OfxStatus paramKeyIndex(OfxParamHandle, OfxTime, int, int*) { return kOfxStatFailed; }
OfxStatus paramDeleteKey(OfxParamHandle, OfxTime) { return kOfxStatErrBadIndex; }
OfxStatus paramDeleteAllKeys(OfxParamHandle) { return kOfxStatOK; }
OfxStatus paramCopy(OfxParamHandle, OfxParamHandle, OfxTime, const OfxRangeD*) { return kOfxStatErrUnsupported; }
OfxStatus paramEditBegin(OfxParamSetHandle, const char*) { return kOfxStatOK; }
OfxStatus paramEditEnd(OfxParamSetHandle) { return kOfxStatOK; }

OfxParameterSuiteV1 g_paramSuite = {
    paramDefine, paramGetHandle, paramSetProps, paramProps, paramGetValue, paramGetValueAtTime,
    paramUnsupportedAtTime, paramIntegral, paramUnsupported, paramUnsupportedAtTime, paramNumKeys, paramKeyTime,
    paramKeyIndex, paramDeleteKey, paramDeleteAllKeys, paramCopy, paramEditBegin, paramEditEnd};

// ---- Small suites -----------------------------------------------------------------------------------------------

OfxStatus memoryAlloc(void*, size_t size, void** out) {
    *out = std::malloc(size);
    return *out ? kOfxStatOK : kOfxStatErrMemory;
}
OfxStatus memoryFree(void* p) {
    std::free(p);
    return kOfxStatOK;
}
OfxMemorySuiteV1 g_memorySuite = {memoryAlloc, memoryFree};

OfxStatus runThreads(OfxThreadFunctionV1 f, unsigned int, void* arg) {
    f(0, 1, arg);
    return kOfxStatOK;
}
OfxStatus cpuCount(unsigned int* n) {
    *n = 1;
    return kOfxStatOK;
}
OfxStatus threadIndex(unsigned int* n) {
    *n = 0;
    return kOfxStatOK;
}
int isSpawned() { return 0; }
OfxStatus mutexCreate(OfxMutexHandle* m, int) {
    static int dummy;
    *m = reinterpret_cast<OfxMutexHandle>(&dummy);
    return kOfxStatOK;
}
OfxStatus mutexAny(const OfxMutexHandle) { return kOfxStatOK; }
OfxMultiThreadSuiteV1 g_threadSuite = {runThreads, cpuCount, threadIndex, isSpawned, mutexCreate,
                                       mutexAny,   mutexAny, mutexAny,    mutexAny};

int g_messages = 0;
std::string g_lastMessage;
OfxStatus message(void*, const char*, const char*, const char* format, ...) {
    ++g_messages;
    char text[1000];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    g_lastMessage = text;
    std::printf("message: %s\n", text);
    return kOfxStatOK;
}
OfxMessageSuiteV1 g_messageSuite = {message};

const void* fetchSuite(OfxPropertySetHandle, const char* name, int version) {
    if (version != 1) return nullptr;
    const std::string n = name;
    if (n == kOfxPropertySuite) return &g_propertySuite;
    if (n == kOfxImageEffectSuite) return &g_effectSuite;
    if (n == kOfxParameterSuite) return &g_paramSuite;
    if (n == kOfxMemorySuite) return &g_memorySuite;
    if (n == kOfxMultiThreadSuite) return &g_threadSuite;
    if (n == kOfxMessageSuite) return &g_messageSuite;
    return nullptr;
}

// ---- Host setup -------------------------------------------------------------------------------------------------

void describeHost(PropertySet& host) {
    const OfxPropertySetHandle h = handle(host);
    setString(h, kOfxPropName, 0, "com.github.warrencorre.RMFXMiniHost");
    setString(h, kOfxPropLabel, 0, "RMFX mini host");
    setInt(h, kOfxPropAPIVersion, 0, 1);
    setInt(h, kOfxPropAPIVersion, 1, 4);
    for (const char* name :
         {kOfxImageEffectHostPropIsBackground, kOfxImageEffectPropSupportsOverlays,
          kOfxImageEffectPropSupportsMultiResolution, kOfxImageEffectPropSupportsTiles,
          kOfxImageEffectPropSupportsMultipleClipDepths, kOfxImageEffectPropSupportsMultipleClipPARs,
          kOfxImageEffectPropSetableFrameRate, kOfxImageEffectPropSetableFielding,
          kOfxParamHostPropSupportsStringAnimation, kOfxParamHostPropSupportsCustomInteract,
          kOfxParamHostPropSupportsChoiceAnimation, kOfxParamHostPropSupportsBooleanAnimation,
          kOfxParamHostPropSupportsCustomAnimation}) {
        setInt(h, name, 0, 0);
    }
    setInt(h, kOfxImageEffectPropTemporalClipAccess, 0, 1);
    setInt(h, kOfxParamHostPropMaxParameters, 0, -1);
    setInt(h, kOfxParamHostPropMaxPages, 0, 0);
    setInt(h, kOfxParamHostPropPageRowColumnCount, 0, 0);
    setInt(h, kOfxParamHostPropPageRowColumnCount, 1, 0);
    setString(h, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    setString(h, kOfxImageEffectPropSupportedContexts, 0, kOfxImageEffectContextFilter);
    setString(h, kOfxImageEffectPropSupportedPixelDepths, 0, kOfxBitDepthFloat);
}

Frame makeFrame(int width, int height, int paddingPixels, float fill) {
    Frame f;
    const int rowPixels = width + paddingPixels;
    f.pixels.assign(static_cast<size_t>(rowPixels) * static_cast<size_t>(height) * 4, fill);
    const OfxPropertySetHandle h = handle(f.props);
    setString(h, kOfxPropType, 0, kOfxTypeImage);
    setInt(h, kOfxImagePropRowBytes, 0, rowPixels * 4 * static_cast<int>(sizeof(float)));
    setDouble(h, kOfxImagePropPixelAspectRatio, 0, 1.0);
    setString(h, kOfxImageEffectPropComponents, 0, kOfxImageComponentRGBA);
    setString(h, kOfxImageEffectPropPixelDepth, 0, kOfxBitDepthFloat);
    setString(h, kOfxImageEffectPropPreMultiplication, 0, kOfxImagePreMultiplied);
    setString(h, kOfxImagePropField, 0, kOfxImageFieldNone);
    setString(h, kOfxImagePropUniqueIdentifier, 0, "frame");
    setDouble(h, kOfxImageEffectPropRenderScale, 0, 1.0);
    setDouble(h, kOfxImageEffectPropRenderScale, 1, 1.0);
    const int bounds[4] = {0, 0, width, height};
    setMany<int, setInt>(h, kOfxImagePropBounds, 4, bounds);
    setMany<int, setInt>(h, kOfxImagePropRegionOfDefinition, 4, bounds);
    return f;
}

void attachFrame(Clip& clip, Frame& frame) {
    // The vector's storage may have moved since makeFrame returned, so the pointer is set here.
    setPointer(handle(frame.props), kOfxImagePropData, 0, frame.pixels.data());
    clip.frame = &frame;
}

PropertySet renderArgs(int width, int height) {
    PropertySet args;
    const OfxPropertySetHandle h = handle(args);
    setDouble(h, kOfxPropTime, 0, 0.0);
    setDouble(h, kOfxImageEffectPropRenderScale, 0, 1.0);
    setDouble(h, kOfxImageEffectPropRenderScale, 1, 1.0);
    setString(h, kOfxImageEffectPropFieldToRender, 0, kOfxImageFieldNone);
    const int window[4] = {0, 0, width, height};
    setMany<int, setInt>(h, kOfxImageEffectPropRenderWindow, 4, window);
    for (const char* name : {kOfxImageEffectPropSequentialRenderStatus, kOfxImageEffectPropInteractiveRenderStatus,
                             kOfxImageEffectPropRenderQualityDraft}) {
        setInt(h, name, 0, 0);
    }
    return args;
}

bool contains(const PropertySet& p, const char* property, const char* value) {
    const auto it = p.strings.find(property);
    if (it == p.strings.end()) return false;
    for (const std::string& s : it->second) {
        if (s == value) return true;
    }
    return false;
}

std::string readLogs() {
    std::ostringstream all;
    for (const auto& file : std::filesystem::directory_iterator(std::getenv("RMFX_DATA_DIR"))) {
        if (file.path().extension() == ".log") all << std::ifstream(file.path()).rdbuf();
    }
    return all.str();
}

// The value of `key` in the last log line that starts with `event`.
std::string logged(const std::string& log, const std::string& event, const std::string& key) {
    std::istringstream lines(log);
    std::string line, found;
    while (std::getline(lines, line)) {
        if (line.rfind(event + " ", 0) != 0) continue;
        const size_t at = line.find(" " + key + "=");
        if (at == std::string::npos) continue;
        const size_t start = at + key.size() + 2;
        found = line.substr(start, line.find(' ', start) - start);
    }
    return found;
}
std::string loggedCode(const std::string& log, const std::string& key) {
    const std::string value = logged(log, "render", key);
    return value.substr(0, value.find('/'));
}

// Renders one frame of a clip slowed to 25%, the way Resolve delivers it. Needs Probe Reach 8.
void checkSlowMotion(OfxPlugin* plugin, Effect& instance) {
    constexpr int kWidth = 160, kHeight = 90, kSourceFrames = 12, kFirstCode = 40;
    constexpr int kRowBytes = kWidth * 4 * static_cast<int>(sizeof(float));
    constexpr double kTime = 14.0, kSpeed = 0.25;
    constexpr int kSrcFrame = static_cast<int>(kTime * kSpeed);  // 3
    std::vector<Frame> frames;
    for (int i = 0; i < kSourceFrames; ++i) {
        frames.push_back(makeFrame(kWidth, kHeight, 0, 0.25f));
        paintFrameCode({frames.back().pixels.data(), kRowBytes, {0, 0, kWidth, kHeight}}, kFirstCode + i);
    }
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip unused;
    for (Frame& frame : frames) {
        attachFrame(unused, frame);
        source.media.push_back(&frame);
    }
    source.renderTime = kTime;
    source.srcFrame = kSrcFrame;
    Frame dst = makeFrame(kWidth, kHeight, 0, -1.0f);
    attachFrame(instance.clips[kOfxImageEffectOutputClipName], dst);

    PropertySet args = renderArgs(kWidth, kHeight);
    setDouble(handle(args), kOfxPropTime, 0, kTime);
    setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, kSrcFrame);
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
    CHECK(dst.pixels == frames[kSrcFrame].pixels);
    CHECK(g_imagesOut == 0);

    const std::string log = readLogs();
    CHECK(logged(log, "render", "srcframe") == "3");
    CHECK(loggedCode(log, "here") == "43" && loggedCode(log, "t+half") == "43");
    CHECK(loggedCode(log, "t-1") == "42" && loggedCode(log, "t1") == "44" && loggedCode(log, "t7") == "50");
    CHECK(loggedCode(log, "t-3") == "40" && loggedCode(log, "t-8") == "40");  // before the start of the media
    CHECK(logged(log, "render", "here") != logged(log, "render", "t1"));

    source.srcFrame = kSourceFrames - 1;
    source.renderTime = (kSourceFrames - 1) / kSpeed;
    setDouble(handle(args), kOfxPropTime, 0, source.renderTime);
    setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, source.srcFrame);
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
    const std::string end = readLogs();
    CHECK(loggedCode(end, "here") == "51" && logged(end, "render", "t1") == logged(end, "render", "here"));
    CHECK(g_imagesOut == 0);
    source.media.clear();
}

void setModelFolder(const std::string& folder) {
    std::ofstream(std::filesystem::path(std::getenv("RMFX_DATA_DIR")) / "model_folder.txt") << folder << "\n";
}

// Mode 1 against the fake worker, which mixes two pictures and marks the first (top left) pixel.
void checkSpeed(OfxPlugin* plugin, Effect& instance) {
    constexpr int kWidth = 6, kHeight = 4, kLevels[] = {51, 151, 251};
    std::vector<Frame> frames;
    for (const int level : kLevels) {
        frames.push_back(makeFrame(kWidth, kHeight, 1, static_cast<float>(level) / 255));
        for (size_t i = 3; i < frames.back().pixels.size(); i += 4) frames.back().pixels[i] = 1.0f;
    }
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip unused;
    for (Frame& frame : frames) {
        attachFrame(unused, frame);
        source.media.push_back(&frame);
    }
    setDouble(handle(source.props), kOfxImageEffectPropFrameRate, 0, 24.0);
    Frame dst = makeFrame(kWidth, kHeight, 0, -1.0f);
    attachFrame(instance.clips[kOfxImageEffectOutputClipName], dst);
    Param& speed = instance.params["speedPercent"];
    Param& clipRate = instance.params["clipFrameRate"];
    PropertySet args = renderArgs(kWidth, kHeight);

    // Renders one frame, and returns what the log calls it.
    const auto render = [&](double time, int srcFrame) {
        std::fill(dst.pixels.begin(), dst.pixels.end(), -1.0f);
        source.renderTime = time;
        source.srcFrame = srcFrame;
        setDouble(handle(args), kOfxPropTime, 0, time);
        setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, srcFrame);
        CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
        CHECK(g_imagesOut == 0);
        return logged(readLogs(), "render", "shown");
    };
    // True if the picture has this level everywhere, and the mark exactly when it should come from the worker.
    const auto picture = [&](int level, bool marked) {
        constexpr size_t kTopLeft = static_cast<size_t>(kHeight - 1) * kWidth * 4;  // OFX pictures start at the bottom
        bool good = true;
        for (size_t i = 0; i < dst.pixels.size(); ++i) {
            const size_t inMark = i - kTopLeft;  // red, green, blue are 3, 2, 1
            const bool mark = marked && i >= kTopLeft && inMark < 3;
            good &= dst.pixels[i] == (i % 4 == 3 ? 1.0f : static_cast<float>(mark ? 3 - static_cast<int>(inMark) : level) / 255);
        }
        return good;
    };

    // The effect has just been dropped on a clip at 25%: no speed entered yet, so no complaint.
    speed.value = 100;
    CHECK(render(5, 1) == "original" && picture(151, false) && g_messages == 0);

    speed.value = 25;
    CHECK(render(1, 0) == "failed" && picture(51, false));  // no model folder is set yet
    CHECK(render(1, 0) == "failed" && g_messages == 1);  // not once per frame
    setModelFolder("C:\\some folder\\good");
    CHECK(render(0, 0) == "original" && picture(51, false));
    CHECK(render(1, 0) == "generated" && picture(76, true));
    CHECK(render(1, 0) == "cached" && picture(76, true));
    CHECK(render(3, 0) == "generated" && picture(126, true));
    CHECK(render(4, 1) == "original" && picture(151, false));
    CHECK(render(5, 1) == "generated" && picture(176, true));
    CHECK(render(4, 0) == "next" && picture(151, false));  // as if Resolve had rounded the other way
    CHECK(render(9, 2) == "same" && picture(251, false));  // nothing comes after the last frame

    // 50% of a 30 fps clip on a 24 fps timeline moves 0.625 source frames at a time.
    speed.value = 50;
    clipRate.value = 5;
    CHECK(clipRate.props.strings[kOfxParamPropChoiceOption].at(5) == "30");
    CHECK(render(2, 1) == "cached" && picture(176, true));  // 1.25, the same picture as above
    clipRate.value = 0;
    CHECK(g_messages == 1);

    CHECK(render(5, 1) == "failed" && picture(151, false));  // 50% entered for a clip at 25%
    CHECK(g_messages == 2 && g_lastMessage.find("the speed entered does not match the clip") != std::string::npos);

    speed.value = 25;
    setModelFolder("C:\\some folder\\always_crashes");
    CHECK(render(1, 0) == "failed" && picture(51, false) && g_messages == 3);
    setModelFolder("C:\\some folder\\percent_sign");  // a percent sign must arrive as it is
    CHECK(render(1, 0) == "failed" && g_messages == 4 && g_lastMessage.find("100%s sure") != std::string::npos);

    setModelFolder("C:\\some folder\\slow");
    CHECK(render(1, 0) == "generated");
    g_abort = 1;
    CHECK(render(2, 0) == "cancelled" && picture(51, false));
    CHECK(std::atof(logged(readLogs(), "render", "total_ms").c_str()) < 400.0);  // the slow worker needs 600
    CHECK(logged(readLogs(), "render", "aborted") == "1");
    g_abort = 0;
    CHECK(render(2, 0) == "generated" && picture(101, true));
    CHECK(g_messages == 4);
    CHECK(readLogs().find("some folder") == std::string::npos);

    args.ints.erase(kOfxImageEffectPropSrcFrame);  // a host other than Resolve
    setDouble(handle(args), kOfxPropTime, 0, 1);
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
    CHECK(logged(readLogs(), "render", "shown") == "failed" && picture(51, false));
    speed.value = 100;
    source.media.clear();
}

// Clip Frame Rate on Automatic: a 28 fps clip at 25% on a 24 fps timeline, as in the user's first camera test.
void checkFileRate(OfxPlugin* plugin, Effect& instance) {
    constexpr int kWidth = 4, kHeight = 2;
    std::vector<Frame> frames(257);
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip unused;
    for (size_t i = 0; i < frames.size(); ++i) {
        frames[i] = makeFrame(kWidth, kHeight, 0, static_cast<float>(i % 16) / 16);
        attachFrame(unused, frames[i]);
        source.media.push_back(&frames[i]);
    }
    setDouble(handle(source.props), kOfxImageEffectPropFrameRate, 0, 24.0);
    setDouble(handle(source.props), kOfxImageEffectPropFrameRange, 0, 0.0);
    setDouble(handle(source.props), kOfxImageEffectPropFrameRange, 1, 880.0);
    Frame dst = makeFrame(kWidth, kHeight, 0, -1.0f);
    attachFrame(instance.clips[kOfxImageEffectOutputClipName], dst);
    PropertySet args = renderArgs(kWidth, kHeight);
    setModelFolder("C:\\some folder\\good");
    Param& clipRate = instance.params["clipFrameRate"];
    clipRate.value = 13;
    instance.params["speedPercent"].value = 25;

    const std::filesystem::path movieFile = std::filesystem::path(std::getenv("RMFX_DATA_DIR")) / L"clip \u00f1 \u65e5.mp4";
    const auto useFile = [&](const std::string& bytes) {
        std::ofstream(movieFile, std::ios::binary) << bytes;
    };
    const auto render = [&](int time, double step) {
        source.renderTime = time;
        source.srcFrame = static_cast<int>(time * step);
        setDouble(handle(args), kOfxPropTime, 0, time);
        setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, source.srcFrame);
        CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
        CHECK(g_imagesOut == 0);
        return logged(readLogs(), "render", "shown");
    };
    const double step = 0.25 * 28 / 24;

    // The file cannot be found: the timeline's rate is taken, which is wrong here.
    const int messages = g_messages;
    CHECK(render(100, step) == "failed" && g_messages == messages + 1);
    CHECK(logged(readLogs(), "render", "rate_unreadable") == "1");
    CHECK(render(100, 0.25) == "original" && render(101, 0.25) == "generated");

    // Resolve names files in UTF-8.
    useFile(movie(track("soun", 48000, {{400, 1024}}) + track("vide", 90000, {{156, 3213}, {100, 3213}, {1, 3253}})));
    const std::string name = movieFile.u8string();
    setString(handle(instance.props), kOfxImageEffectPropSrcFilePath, 0, name.c_str());
    int fits = 0;
    for (int time = 1; time < 880; time += 13) {
        const std::string shown = render(time, step);
        fits += shown == "generated" || shown == "cached" || shown == "original";
    }
    CHECK(fits == 68);
    CHECK(logged(readLogs(), "render", "clip_fps") == "28");
    CHECK(logged(readLogs(), "media", "frames") == "257");
    CHECK(readLogs().find("clip \xc3\xb1") == std::string::npos);
    CHECK(g_messages == messages + 1);

    // A rate that is not in the list, typed in.
    clipRate.value = 14;
    instance.params["otherFrameRate"].value = 28;
    CHECK(render(101, step) == "generated" && render(101, step) == "cached");
    instance.params["otherFrameRate"].value = 20;
    CHECK(render(101, step) == "failed");

    instance.params["speedPercent"].value = 100;
    clipRate.value = 13;
    CHECK(render(5, 1) == "original");  // no speed entered yet
    clipRate.value = 0;
    source.media.clear();
}

// Smooth Held Drawings at 50% speed: a bright square jumps every three frames while the background gets a
// little brighter, then another shot begins.
void checkHolds(OfxPlugin* plugin, Effect& instance) {
    constexpr int kWidth = 96, kHeight = 64, kFrames = 12, kCut = 9;
    std::vector<Frame> frames;
    for (int i = 0; i < kFrames; ++i) {
        frames.push_back(makeFrame(kWidth, kHeight, 0, 1.0f));
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const bool square = x / 24 == i / 3 && y >= 16 && y < 40;
                const int level = i >= kCut ? 255 - (x + y) : square ? 200 : 20 + x % 7 + 2 * i;
                for (int c = 0; c < 3; ++c) frames.back().pixels[static_cast<size_t>((y * kWidth + x) * 4 + c)] = static_cast<float>(level) / 255;
            }
        }
    }
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip unused;
    for (Frame& frame : frames) {
        attachFrame(unused, frame);
        source.media.push_back(&frame);
    }
    Frame dst = makeFrame(kWidth, kHeight, 0, -1.0f);
    attachFrame(instance.clips[kOfxImageEffectOutputClipName], dst);
    PropertySet args = renderArgs(kWidth, kHeight);
    setModelFolder("C:\\some folder\\good");
    instance.params["speedPercent"].value = 50;
    instance.params["smoothHolds"].value = 1;

    // "what from-to", in frames of the clip.
    const auto render = [&](double time, int srcFrame) {
        source.renderTime = time;
        source.srcFrame = srcFrame;
        setDouble(handle(args), kOfxPropTime, 0, time);
        setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, srcFrame);
        CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
        CHECK(g_imagesOut == 0);
        const std::string log = readLogs();
        const auto frame = [&](const char* key) { return std::to_string(srcFrame + std::atoi(logged(log, "render", key).c_str())); };
        return logged(log, "render", "shown") + " " + frame("from") + "-" + frame("to");
    };
    // The worker's picture is a mix of the two frames, so a pixel tells which frames and how much of each.
    const auto mixed = [&](int first, int second, double amount) {
        bool good = true;
        for (size_t i = 0; i < static_cast<size_t>((kHeight - 1) * kWidth) * 4; ++i) {  // without the marked top row
            const double a = frames[static_cast<size_t>(first)].pixels[i], b = frames[static_cast<size_t>(second)].pixels[i];
            good &= std::abs(dst.pixels[i] - (a + (b - a) * amount)) < 0.003;
        }
        return good;
    };
    CHECK(render(0, 0) == "original 0-1" && dst.pixels == frames[0].pixels);
    for (int time = 1; time < 18; ++time) {
        const int from = time / 6 * 3, to = from + 3;
        const std::string place = " " + std::to_string(from) + "-" + std::to_string(to);
        if (to == kCut) break;
        const std::string shown = render(time, time / 2);
        CHECK(time % 6 == 0 ? shown.rfind("original", 0) == 0 : shown == "generated" + place);
        CHECK(mixed(from, to, time % 6 / 6.0));
    }
    CHECK(render(8, 3) == "cached 3-6" && mixed(3, 6, 2 / 6.0));  // as if Resolve had rounded the other way
    CHECK(render(17, 8) == "before_cut 8-8" && dst.pixels == frames[8].pixels);
    CHECK(render(18, 8) == "next 8-8" && dst.pixels == frames[9].pixels);
    CHECK(render(18, 9) == "original 9-10" && dst.pixels == frames[9].pixels);
    CHECK(render(23, 11) == "same 11-12" && dst.pixels == frames[11].pixels);

    instance.params["smoothHolds"].value = 0;
    CHECK(render(1, 0) == "generated 0-1" && render(5, 2) == "generated 2-3" && mixed(2, 3, 0.5));
    instance.params["speedPercent"].value = 100;
    source.media.clear();
}

// For tools/compare_rife.py: slows a clip of raw BGR frames down to a whole percentage, as Resolve would, and writes
// every output frame.
struct RawJob {
    int width, height;
    const char *input, *output;
    int speed;
    bool smoothHolds;
};

bool renderRaw(OfxPlugin* plugin, Effect& instance, const RawJob& job) {
    std::ifstream in(job.input, std::ios::binary);
    const size_t row = static_cast<size_t>(job.width) * 3, size = row * static_cast<size_t>(job.height);
    std::vector<unsigned char> bgr(size);
    std::vector<Frame> frames;
    // Byte `i` of a top-down BGR picture is colour 2 - i % 3 of the same pixel in a bottom-up RGBA one.
    const auto at = [&](size_t i) {
        const size_t y = static_cast<size_t>(job.height) - 1 - i / row, x = i % row / 3;
        return (y * static_cast<size_t>(job.width) + x) * 4 + 2 - i % 3;
    };
    while (in.read(reinterpret_cast<char*>(bgr.data()), static_cast<std::streamsize>(size))) {
        frames.push_back(makeFrame(job.width, job.height, 0, 1.0f));
        for (size_t i = 0; i < size; ++i) frames.back().pixels[at(i)] = static_cast<float>(bgr[i]) / 255.0f;
    }
    if (frames.size() < 2) return false;
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip unused;
    for (Frame& frame : frames) {
        attachFrame(unused, frame);
        source.media.push_back(&frame);
    }
    Frame dst = makeFrame(job.width, job.height, 0, 0.0f);
    attachFrame(instance.clips[kOfxImageEffectOutputClipName], dst);
    PropertySet args = renderArgs(job.width, job.height);
    std::ofstream out(job.output, std::ios::binary);
    instance.params["speedPercent"].value = job.speed;
    instance.params["smoothHolds"].value = job.smoothHolds;
    const int length = static_cast<int>(frames.size()) * 100 / job.speed;
    for (int time = 0; time < length; ++time) {
        source.renderTime = time;
        source.srcFrame = time * job.speed / 100;
        setDouble(handle(args), kOfxPropTime, 0, time);
        setInt(handle(args), kOfxImageEffectPropSrcFrame, 0, source.srcFrame);
        if (plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) != kOfxStatOK) return false;
        const std::string log = readLogs();
        const auto value = [&](const char* key) { return logged(log, "render", key); };
        std::printf("%s %s %s %s\n", value("shown").c_str(), value("shown_ms").c_str(), value("from").c_str(), value("to").c_str());
        for (size_t i = 0; i < size; ++i) bgr[i] = static_cast<unsigned char>(std::lround(dst.pixels[at(i)] * 255.0f));
        out.write(reinterpret_cast<const char*>(bgr.data()), static_cast<std::streamsize>(size));
    }
    return static_cast<bool>(out);
}

template <class F>
F exported(HMODULE module, const char* name) {
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

void run(HMODULE module, const RawJob* job) {
    const auto count = exported<int (*)()>(module, "OfxGetNumberOfPlugins");
    const auto get = exported<OfxPlugin* (*)(int)>(module, "OfxGetPlugin");
    CHECK(count && get);
    if (!count || !get) return;
    CHECK(count() == 1);
    OfxPlugin* plugin = get(0);
    CHECK(plugin != nullptr);
    if (!plugin) return;
    std::printf("plugin: %s %u.%u\n", plugin->pluginIdentifier, plugin->pluginVersionMajor,
                plugin->pluginVersionMinor);
    CHECK(std::strcmp(plugin->pluginApi, kOfxImageEffectPluginApi) == 0);
    CHECK(std::strcmp(plugin->pluginIdentifier, "com.github.warrencorre.RIFEMotionFX") == 0);

    PropertySet hostProps;
    describeHost(hostProps);
    OfxHost host = {handle(hostProps), fetchSuite};
    plugin->setHost(&host);
    CHECK(plugin->mainEntry(kOfxActionLoad, nullptr, nullptr, nullptr) == kOfxStatOK);

    Effect descriptor;
    setString(handle(descriptor.props), kOfxPropType, 0, kOfxTypeImageEffect);
    setString(handle(descriptor.props), kOfxPluginPropFilePath, 0, "");
    descriptor.props.strings[kOfxImageEffectPropSupportedContexts];  // hosts declare these lists empty
    descriptor.props.strings[kOfxImageEffectPropSupportedPixelDepths];
    CHECK(plugin->mainEntry(kOfxActionDescribe, handle(descriptor), nullptr, nullptr) == kOfxStatOK);
    CHECK(contains(descriptor.props, kOfxPropLabel, "RIFE Motion FX"));
    CHECK(contains(descriptor.props, kOfxImageEffectPropSupportedContexts, kOfxImageEffectContextFilter));
    CHECK(contains(descriptor.props, kOfxImageEffectPropSupportedPixelDepths, kOfxBitDepthFloat));

    PropertySet retimerArgs;
    setString(handle(retimerArgs), kOfxImageEffectPropContext, 0, kOfxImageEffectContextRetimer);
    Effect retimer = descriptor;
    CHECK(plugin->mainEntry(kOfxImageEffectActionDescribeInContext, handle(retimer), handle(retimerArgs), nullptr) ==
          kOfxStatOK);
    CHECK(retimer.params.count(kOfxImageEffectRetimerParamName) == 1);

    PropertySet contextArgs;
    setString(handle(contextArgs), kOfxImageEffectPropContext, 0, kOfxImageEffectContextFilter);
    Effect instance = descriptor;
    CHECK(plugin->mainEntry(kOfxImageEffectActionDescribeInContext, handle(instance), handle(contextArgs), nullptr) ==
          kOfxStatOK);
    CHECK(instance.clips.count(kOfxImageEffectSimpleSourceClipName) == 1);
    CHECK(instance.clips.count(kOfxImageEffectOutputClipName) == 1);
    CHECK(instance.params.count("speedPercent") == 1);
    if (g_failures) return;

    setString(handle(instance.props), kOfxPropType, 0, kOfxTypeImageEffectInstance);
    setString(handle(instance.props), kOfxImageEffectPropContext, 0, kOfxImageEffectContextFilter);
    Param& speed = instance.params["speedPercent"];
    speed.value = speed.props.doubles[kOfxParamPropDefault].at(0);
    CHECK(speed.value == 100.0);
    Param& reach = instance.params["probeReach"];
    reach.value = reach.props.ints[kOfxParamPropDefault].at(0);
    CHECK(reach.value == 0.0);
    Param& clipRate = instance.params["clipFrameRate"];
    CHECK(clipRate.props.ints[kOfxParamPropDefault].at(0) == 13);
    CHECK(clipRate.props.strings[kOfxParamPropChoiceOption].at(13) == "Automatic (from the file)");
    CHECK(instance.params["smoothHolds"].props.ints[kOfxParamPropDefault].at(0) == 0);
    PropertySet createArgs;
    setString(handle(createArgs), kOfxImageEffectPropResolvePage, 0, "Edit");
    setString(handle(instance.props), kOfxImageEffectPropSrcFilePath, 0, "C:\\private folder\\clip.mp4");
    CHECK(plugin->mainEntry(kOfxActionCreateInstance, handle(instance), handle(createArgs), nullptr) == kOfxStatOK);
    if (g_failures) return;

    if (job) {
        CHECK(renderRaw(plugin, instance, *job));
        CHECK(plugin->mainEntry(kOfxActionDestroyInstance, handle(instance), nullptr, nullptr) == kOfxStatOK);
        CHECK(plugin->mainEntry(kOfxActionUnload, nullptr, nullptr, nullptr) == kOfxStatOK);
        return;
    }

    constexpr int kWidth = 5, kHeight = 3, kPadding = 2;
    Frame src = makeFrame(kWidth, kHeight, kPadding, 0.25f);
    Frame dst = makeFrame(kWidth, kHeight, 0, -1.0f);
    Clip& source = instance.clips[kOfxImageEffectSimpleSourceClipName];
    Clip& output = instance.clips[kOfxImageEffectOutputClipName];
    attachFrame(source, src);
    attachFrame(output, dst);
    PropertySet args = renderArgs(kWidth, kHeight);

    // The probe must see every frame, so it never lets the host skip a render.
    PropertySet identity;
    setString(handle(identity), kOfxPropName, 0, "");
    setDouble(handle(identity), kOfxPropTime, 0, 0.0);
    CHECK(plugin->mainEntry(kOfxImageEffectActionIsIdentity, handle(instance), handle(args), handle(identity)) ==
          kOfxStatReplyDefault);
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatOK);
    bool correct = true;
    for (const float value : dst.pixels) correct &= value == 0.25f;
    CHECK(correct);
    CHECK(g_imagesOut == 0);

    // Bad input must produce an error status, not a crash, and must not leak images.
    source.frame = nullptr;
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) == kOfxStatFailed);
    attachFrame(source, src);
    setString(handle(src.props), kOfxImageEffectPropPixelDepth, 0, kOfxBitDepthByte);
    CHECK(plugin->mainEntry(kOfxImageEffectActionRender, handle(instance), handle(args), nullptr) ==
          kOfxStatErrUnsupported);
    CHECK(g_imagesOut == 0);

    setString(handle(src.props), kOfxImageEffectPropPixelDepth, 0, kOfxBitDepthFloat);

    reach.value = 8;
    checkSlowMotion(plugin, instance);
    reach.value = 0;
    checkSpeed(plugin, instance);
    checkHolds(plugin, instance);
    checkFileRate(plugin, instance);

    PropertySet needed;
    PropertySet neededArgs;
    setDouble(handle(neededArgs), kOfxPropTime, 0, 10.0);
    CHECK(plugin->mainEntry(kOfxImageEffectActionGetFramesNeeded, handle(instance), handle(neededArgs),
                            handle(needed)) == kOfxStatOK);
    CHECK((needed.doubles["OfxImageClipPropFrameRange_Source"] == std::vector<double>{10.0, 11.0}));
    instance.params["smoothHolds"].value = 1;
    PropertySet neededForHolds;
    CHECK(plugin->mainEntry(kOfxImageEffectActionGetFramesNeeded, handle(instance), handle(neededArgs),
                            handle(neededForHolds)) == kOfxStatOK);
    CHECK((neededForHolds.doubles["OfxImageClipPropFrameRange_Source"] == std::vector<double>{5.0, 16.0}));

    const std::string log = readLogs();
    CHECK(log.find("prop=OfxPropName value=\"com.github.warrencorre.RMFXMiniHost\"") != std::string::npos);
    CHECK(log.find("page=Edit") != std::string::npos);
    CHECK(log.find("file=\"clip.mp4\"") != std::string::npos);
    CHECK(log.find("private folder") == std::string::npos);

    CHECK(plugin->mainEntry(kOfxActionDestroyInstance, handle(instance), nullptr, nullptr) == kOfxStatOK);
    CHECK(plugin->mainEntry(kOfxActionUnload, nullptr, nullptr, nullptr) == kOfxStatOK);
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // keep the output if the plugin crashes
    RawJob job = {};
    if (argc == 7 || (argc == 8 && std::strcmp(argv[7], "smooth") == 0)) {
        job = {std::atoi(argv[2]), std::atoi(argv[3]), argv[4], argv[5], std::atoi(argv[6]), argc == 8};
    } else if (argc != 2) {
        std::printf("usage: mini_host <plugin.ofx> [<width> <height> <frames.bgr> <output.bgr> <speed in %%> [smooth]]\n");
        return 2;
    }
    const char* logFolder = std::getenv("RMFX_DATA_DIR");
    if (!logFolder) {
        std::printf("set RMFX_DATA_DIR to a folder for the log and the settings\n");
        return 2;
    }
    if (argc == 2) std::filesystem::remove(std::filesystem::path(logFolder) / "model_folder.txt");
    for (const auto& file : std::filesystem::directory_iterator(logFolder)) {
        if (file.path().extension() == ".log") std::filesystem::remove(file.path());
    }
    const HMODULE module = LoadLibraryA(argv[1]);
    if (!module) {
        std::printf("cannot load '%s': Windows error %lu\n", argv[1], GetLastError());
        return 1;
    }
    run(module, argc == 2 ? nullptr : &job);
    if (g_failures) {
        for (const std::string& name : g_unknownProperties) {
            std::printf("note: plugin asked for unknown property %s\n", name.c_str());
        }
    }
    FreeLibrary(module);
    std::printf("mini host: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
