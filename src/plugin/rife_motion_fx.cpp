// RIFE Motion FX, Phase 1b: a probe that records what Resolve gives the plugin (see probe.h). The picture passes
// through, apart from the test brightness. There is no frame interpolation yet.

#include "core/frame_code.h"
#include "core/gain.h"
#include "plugin/probe.h"

#include "ofxsImageEffect.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>

namespace {

namespace probe = rmfx::probe;

// Saved in the user's Resolve projects: changing the identifier orphans existing uses of the effect.
constexpr char kIdentifier[] = "com.github.warrencorre.RIFEMotionFX";
constexpr char kName[] = "RIFE Motion FX";
constexpr char kGroup[] = "RIFE Motion FX";
constexpr char kDescription[] =
    "Development build that records how Resolve delivers frames. Frame interpolation is not included yet.";
constexpr char kParamBrightness[] = "testBrightness";
constexpr char kParamReach[] = "probeReach";
constexpr char kParamDelay[] = "probeDelay";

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
          brightness_(fetchDoubleParam(kParamBrightness)),
          reach_(fetchIntParam(kParamReach)),
          delay_(fetchIntParam(kParamDelay)) {
        probe::checkHelperProcessOnce();
    }

    void getFramesNeeded(const OFX::FramesNeededArguments& args, OFX::FramesNeededSetter& frames) override {
        const int reach = reach_->getValueAtTime(args.time);
        frames.setFramesNeeded(*source_, {args.time - reach, args.time + reach});
    }

    void render(const OFX::RenderArguments& args) override {
        const ActiveRender active;
        const double start = probe::milliseconds();
        const std::unique_ptr<OFX::Image> dst(output_->fetchImage(args.time));
        const std::unique_ptr<OFX::Image> src(source_->fetchImage(args.time));
        if (!dst || !src || !dst->getPixelData() || !src->getPixelData()) {
            OFX::throwSuiteStatusException(kOfxStatFailed);
        }
        if (!isFloatRgba(*dst) || !isFloatRgba(*src)) {
            OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        }
        rmfx::applyGain(view(*src), {dst->getPixelData(), dst->getRowBytes(), toRect(dst->getBounds())},
                        toRect(args.renderWindow), static_cast<float>(brightness_->getValueAtTime(args.time)));
        record(args, *src, active.count, start);
    }

private:
    void record(const OFX::RenderArguments& args, const OFX::Image& src, int activeRenders, double start) {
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
            .add("here", describeImage(src));

        const double fetchStart = probe::milliseconds();
        const int reach = reach_->getValueAtTime(args.time);
        for (int offset = -reach; offset <= reach; ++offset) {
            if (offset != 0) line.add(("t" + std::to_string(offset)).c_str(), fetchAt(args.time + offset));
        }
        if (reach > 0) line.add("t+half", fetchAt(args.time + 0.5));
        line.add("fetch_ms", probe::milliseconds() - fetchStart);

        line.add("delay_done_ms", waitForDelay(args.time));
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

    // Imitates slow inference. Stops early when the host cancels; returns how long it waited.
    double waitForDelay(double time) {
        const double start = probe::milliseconds();
        const double wanted = delay_->getValueAtTime(time);
        double waited = 0.0;
        while (waited < wanted && !abort()) {
            Sleep(static_cast<DWORD>(std::min(25.0, wanted - waited)) + 1);
            waited = probe::milliseconds() - start;
        }
        return waited;
    }

    // Owned by the support library.
    OFX::Clip* output_;
    OFX::Clip* source_;
    OFX::DoubleParam* brightness_;
    OFX::IntParam* reach_;
    OFX::IntParam* delay_;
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
        OFX::DoubleParamDescriptor* brightness = desc.defineDoubleParam(kParamBrightness);
        brightness->setLabels("Test Brightness", "Test Brightness", "Test Brightness");
        brightness->setScriptName(kParamBrightness);
        brightness->setHint("Temporary control that shows the effect is running. 1 leaves the image unchanged.");
        brightness->setDefault(1.0);
        brightness->setRange(0.0, 4.0);
        brightness->setDisplayRange(0.0, 4.0);
        brightness->setIncrement(0.05);
        brightness->setDoubleType(OFX::eDoubleTypeScale);
        page->addChild(*brightness);

        defineProbeParam(desc, page, kParamReach, "Probe Reach", "How many frames before and after to inspect.", 8, 48);
        defineProbeParam(desc, page, kParamDelay, "Probe Delay (ms)", "Extra waiting time per frame.", 0, 5000);

        if (context == OFX::eContextRetimer) {
            desc.defineDoubleParam(kOfxImageEffectRetimerParamName);  // required by the OFX standard
        }
    }

    OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) override {
        return new RifeMotionFx(handle);
    }

private:
    static void defineProbeParam(OFX::ImageEffectDescriptor& desc, OFX::PageParamDescriptor* page, const char* name,
                                 const char* label, const char* hint, int defaultValue, int maximum) {
        OFX::IntParamDescriptor* param = desc.defineIntParam(name);
        param->setLabels(label, label, label);
        param->setScriptName(name);
        param->setHint(hint);
        param->setDefault(defaultValue);
        param->setRange(0, maximum);
        param->setDisplayRange(0, maximum);
        param->setAnimates(false);
        page->addChild(*param);
    }
};

}  // namespace

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray& factories) {
    static RifeMotionFxFactory factory;
    factories.push_back(&factory);
}
