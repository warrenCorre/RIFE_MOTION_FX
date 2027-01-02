// RIFE Motion FX, Phase 2 step 4: RIFE runs, but only at a test position that the user sets by hand. Following the speed
// of a slowed clip is the next step. Also records what Resolve gives the plugin (see probe.h).

#include "core/frame_code.h"
#include "core/frames.h"
#include "plugin/probe.h"
#include "plugin/rife.h"

#include "ofxsImageEffect.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>

namespace {

namespace probe = rmfx::probe;

// Saved in the user's Resolve projects: changing the identifier orphans existing uses of the effect.
constexpr char kIdentifier[] = "com.github.warrencorre.RIFEMotionFX";
constexpr char kName[] = "RIFE Motion FX";
constexpr char kGroup[] = "RIFE Motion FX";
constexpr char kDescription[] =
    "Development build. RIFE Test Position makes a RIFE frame between each frame and the next one. Following a clip's "
    "speed is not included yet.";
constexpr char kParamPosition[] = "testPosition";
constexpr char kParamReach[] = "probeReach";

std::atomic<int> g_activeRenders{0};
std::atomic<int> g_nextInstance{1};

struct ActiveRender {
    const int count = ++g_activeRenders;
    ~ActiveRender() { --g_activeRenders; }
};

rmfx::Rect toRect(const OfxRectI& r) { return {r.x1, r.y1, r.x2, r.y2}; }

rmfx::ConstImage view(const OFX::Image& image) {
    return {image.getPixelData(), image.getRowBytes(), toRect(image.getBounds())};
}

bool isFloatRgba(const OFX::Image& image) {
    return image.getPixelDepth() == OFX::eBitDepthFloat && image.getPixelComponents() == OFX::ePixelComponentRGBA;
}

// "code/signature/id": the source frame seen in the picture, a hash of its pixels, and a hash of the host's own
// identifier for the image.
std::string describeImage(const OFX::Image& image) {
    if (!image.getPixelData() || !isFloatRgba(image)) return "unreadable";
    char text[64];
    std::snprintf(text, sizeof text, "%d/%08x/%04x", rmfx::readFrameCode(view(image)),
                  rmfx::imageSignature(view(image)),
                  static_cast<unsigned>(std::hash<std::string>{}(image.getUniqueIdentifier()) & 0xffff));
    return text;
}

// Exceptions thrown here are turned into OFX status codes by the support library and never reach the host.
class RifeMotionFx : public OFX::ImageEffect {
public:
    explicit RifeMotionFx(OfxImageEffectHandle handle)
        : ImageEffect(handle),
          output_(fetchClip(kOfxImageEffectOutputClipName)),
          source_(fetchClip(kOfxImageEffectSimpleSourceClipName)),
          position_(fetchDoubleParam(kParamPosition)),
          reach_(fetchIntParam(kParamReach)) {}

    void getFramesNeeded(const OFX::FramesNeededArguments& args, OFX::FramesNeededSetter& frames) override {
        const int reach = reach_->getValueAtTime(args.time);
        frames.setFramesNeeded(*source_, {args.time - reach, args.time + std::max(reach, 1)});
    }

    void render(const OFX::RenderArguments& args) override {
        const ActiveRender active;
        const double start = probe::milliseconds();
        std::unique_ptr<OFX::Image> dst(output_->fetchImage(args.time));
        std::unique_ptr<OFX::Image> src(source_->fetchImage(args.time));
        if (!dst || !src || !dst->getPixelData() || !src->getPixelData()) {
            OFX::throwSuiteStatusException(kOfxStatFailed);
        }
        if (!isFloatRgba(*dst) || !isFloatRgba(*src)) {
            OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        }
        const rmfx::MutableImage out = {dst->getPixelData(), dst->getRowBytes(), toRect(dst->getBounds())};
        const auto position = static_cast<float>(position_->getValueAtTime(args.time));
        const rmfx::WorkerResult result = interpolate(args, *src, position, out);
        // Anything but a RIFE frame means the original frame. After a cancel the host ignores the picture.
        if (result.status != rmfx::WorkerStatus::ok) rmfx::copyPixels(view(*src), out, toRect(args.renderWindow));
        record(args, *src, active.count, position, result, start);
        dst.reset();  // the host may act on the message before this returns
        src.reset();
        if (result.status == rmfx::WorkerStatus::failed) report(result.error);
    }

private:
    // `cancelled` also stands for "nothing to do": at position 0 the original is the right picture.
    rmfx::WorkerResult interpolate(const OFX::RenderArguments& args, const OFX::Image& src, float position,
                                   const rmfx::MutableImage& out) {
        if (!(position > 0.0f && position < 1.0f)) return {rmfx::WorkerStatus::cancelled, {}};
        try {
            const std::unique_ptr<OFX::Image> next(source_->fetchImage(args.time + 1));
            if (!next || !next->getPixelData() || !isFloatRgba(*next)) {
                return {rmfx::WorkerStatus::failed, "the next source frame is not available"};
            }
            return rmfx::interpolateImages(view(src), view(*next), position, out, toRect(args.renderWindow),
                                           [this] { return abort(); });
        } catch (...) {
            return {rmfx::WorkerStatus::failed, "not enough memory, or the next source frame could not be read"};
        }
    }

    // Shows each problem once per session: a message for every frame would make Resolve unusable.
    void report(const std::string& error) {
        static std::mutex mutex;
        static std::set<std::string> reported;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (!reported.insert(error).second) return;
        }
        try {
            sendMessage(OFX::Message::eMessageError, "", "RIFE Motion FX shows original frames: " + error + ".");
        } catch (...) {
            // The host has no messages. The log has it.
        }
    }

    void record(const OFX::RenderArguments& args, const OFX::Image& src, int activeRenders, float position,
                const rmfx::WorkerResult& result, double start) {
        const OfxPropertySetHandle in = probe::currentInArgs();
        const OfxPropertySetHandle clip = source_->getPropertySet().propSetHandle();
        const OfxRectI b = src.getBounds();
        probe::Line line("render");
        line.add("instance", instance_)
            .add("time", args.time)
            .add("srcframe", probe::intProp(in, kOfxImageEffectPropSrcFrame))
            .add("active", activeRenders)
            .add("scale", args.renderScale.x)
            .add("size", std::to_string(b.x2 - b.x1) + "x" + std::to_string(b.y2 - b.y1))
            .add("rowbytes", src.getRowBytes())
            .add("interactive", args.interactiveRenderStatus)
            .add("sequential", args.sequentialRenderStatus)
            .add("draft", args.renderQualityDraft)
            .add("thumbnail", probe::intProp(clip, kOfxImageClipPropThumbnail))
            .add("range", probe::doubleProp(clip, kOfxImageEffectPropFrameRange))
            .add("unmapped_range", probe::doubleProp(clip, kOfxImageEffectPropUnmappedFrameRange))
            .add("fps", probe::doubleProp(clip, kOfxImageEffectPropFrameRate))
            .add("unmapped_fps", probe::doubleProp(clip, kOfxImageEffectPropUnmappedFrameRate))
            .add("here", describeImage(src))
            .add("position", position)
            .add("rife", result.status == rmfx::WorkerStatus::ok ? "ok" : result.status == rmfx::WorkerStatus::failed ? "failed" : "no")
            .add("rife_ms", probe::milliseconds() - start);
        if (!result.error.empty()) line.add("error", '"' + result.error + '"');

        const double fetchStart = probe::milliseconds();
        const int reach = reach_->getValueAtTime(args.time);
        for (int offset = -reach; offset <= reach; ++offset) {
            if (offset != 0) line.add(("t" + std::to_string(offset)).c_str(), fetchAt(args.time + offset));
        }
        if (reach > 0) line.add("t+half", fetchAt(args.time + 0.5));
        line.add("fetch_ms", probe::milliseconds() - fetchStart);

        line.add("aborted", abort() ? 1 : 0).add("total_ms", probe::milliseconds() - start);
    }

    std::string fetchAt(double time) {
        try {
            const std::unique_ptr<OFX::Image> image(source_->fetchImage(time));
            return image ? describeImage(*image) : "no_image";
        } catch (...) {
            return "error";
        }
    }

    // Owned by the support library.
    OFX::Clip* output_;
    OFX::Clip* source_;
    OFX::DoubleParam* position_;
    OFX::IntParam* reach_;
    const int instance_ = g_nextInstance++;
};

class RifeMotionFxFactory : public OFX::PluginFactoryHelper<RifeMotionFxFactory> {
public:
    RifeMotionFxFactory()
        : OFX::PluginFactoryHelper<RifeMotionFxFactory>(kIdentifier, RMFX_VERSION_MAJOR, RMFX_VERSION_MINOR) {}

    // The support library drops some of Resolve's own arguments, so the probe looks at the raw calls.
    OfxPluginEntryPoint* getMainEntry() override {
        return [](const char* action, const void* handle, OfxPropertySetHandle in, OfxPropertySetHandle out) {
            return probe::tracedEntry(&RifeMotionFxFactory::mainEntry, action, handle, in, out);
        };
    }

    void unload() override { rmfx::stopWorker(); }

    void describe(OFX::ImageEffectDescriptor& desc) override {
        desc.setLabels(kName, kName, kName);
        desc.setPluginGrouping(kGroup);
        desc.setPluginDescription(kDescription);
        desc.addSupportedContext(OFX::eContextFilter);
        desc.addSupportedContext(OFX::eContextGeneral);
        desc.addSupportedContext(OFX::eContextRetimer);  // probe only: does Resolve ever ask for it?
        desc.addSupportedBitDepth(OFX::eBitDepthFloat);
        desc.setSingleInstance(false);
        desc.setHostFrameThreading(false);
        desc.setSupportsMultiResolution(false);
        desc.setSupportsTiles(false);
        desc.setTemporalClipAccess(true);
        desc.setRenderTwiceAlways(false);
        desc.setSupportsMultipleClipPARs(false);
    }

    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) override {
        OFX::ClipDescriptor* src = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
        src->addSupportedComponent(OFX::ePixelComponentRGBA);
        src->setTemporalClipAccess(true);
        src->setSupportsTiles(false);
        src->setIsMask(false);

        OFX::ClipDescriptor* dst = desc.defineClip(kOfxImageEffectOutputClipName);
        dst->addSupportedComponent(OFX::ePixelComponentRGBA);
        dst->setSupportsTiles(false);

        OFX::PageParamDescriptor* page = desc.definePageParam("Controls");
        OFX::DoubleParamDescriptor* position = desc.defineDoubleParam(kParamPosition);
        position->setLabels("RIFE Test Position", "RIFE Test Position", "RIFE Test Position");
        position->setScriptName(kParamPosition);
        position->setHint("Temporary test control. 0 shows the original frame. 0.5 shows a RIFE frame halfway to the next one.");
        position->setDefault(0.0);
        position->setRange(0.0, 0.99);
        position->setDisplayRange(0.0, 0.99);
        position->setIncrement(0.05);
        position->setDoubleType(OFX::eDoubleTypeScale);
        page->addChild(*position);

        OFX::IntParamDescriptor* reach = desc.defineIntParam(kParamReach);
        reach->setLabels("Probe Reach", "Probe Reach", "Probe Reach");
        reach->setScriptName(kParamReach);
        reach->setHint("For the log only: how many frames before and after to inspect.");
        reach->setDefault(0);
        reach->setRange(0, 48);
        reach->setDisplayRange(0, 48);
        reach->setAnimates(false);
        page->addChild(*reach);

        if (context == OFX::eContextRetimer) {
            desc.defineDoubleParam(kOfxImageEffectRetimerParamName);  // required by the OFX standard
        }
    }

    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) override {
        return new RifeMotionFx(handle);
    }
};

}  // namespace

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray& factories) {
    static RifeMotionFxFactory factory;
    factories.push_back(&factory);
}
