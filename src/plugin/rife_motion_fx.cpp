// RIFE Motion FX, Phase 1a: proves that our plugin loads, shows a control and renders in Resolve.
// The brightness control is temporary. There is no frame interpolation yet.

#include "core/gain.h"

#include "ofxsImageEffect.h"

#include <memory>
#include <string>

namespace {

// Saved in the user's Resolve projects: changing the identifier orphans existing uses of the effect.
constexpr char kIdentifier[] = "com.github.warrencorre.RIFEMotionFX";
constexpr char kName[] = "RIFE Motion FX";
constexpr char kGroup[] = "RIFE Motion FX";
constexpr char kDescription[] =
    "Development build. Test Brightness only shows that the effect is running; frame interpolation is not "
    "included yet.";
constexpr char kParamBrightness[] = "testBrightness";

rmfx::Rect toRect(const OfxRectI& r) { return {r.x1, r.y1, r.x2, r.y2}; }

bool isFloatRgba(const OFX::Image& image) {
    return image.getPixelDepth() == OFX::eBitDepthFloat && image.getPixelComponents() == OFX::ePixelComponentRGBA;
}

// Exceptions thrown here are turned into OFX status codes by the support library and never reach the host.
class RifeMotionFx : public OFX::ImageEffect {
public:
    explicit RifeMotionFx(OfxImageEffectHandle handle)
        : ImageEffect(handle),
          output_(fetchClip(kOfxImageEffectOutputClipName)),
          source_(fetchClip(kOfxImageEffectSimpleSourceClipName)),
          brightness_(fetchDoubleParam(kParamBrightness)) {}

    void render(const OFX::RenderArguments& args) override {
        const std::unique_ptr<OFX::Image> dst(output_->fetchImage(args.time));
        const std::unique_ptr<OFX::Image> src(source_->fetchImage(args.time));
        if (!dst || !src || !dst->getPixelData() || !src->getPixelData()) {
            OFX::throwSuiteStatusException(kOfxStatFailed);
        }
        if (!isFloatRgba(*dst) || !isFloatRgba(*src)) {
            OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        }
        rmfx::applyGain({src->getPixelData(), src->getRowBytes(), toRect(src->getBounds())},
                        {dst->getPixelData(), dst->getRowBytes(), toRect(dst->getBounds())},
                        toRect(args.renderWindow), static_cast<float>(brightness_->getValueAtTime(args.time)));
    }

    bool isIdentity(const OFX::IsIdentityArguments& args, OFX::Clip*& clip, double& time) override {
        if (brightness_->getValueAtTime(args.time) != 1.0) {
            return false;
        }
        clip = source_;
        time = args.time;
        return true;
    }

private:
    // Owned by the support library.
    OFX::Clip* output_;
    OFX::Clip* source_;
    OFX::DoubleParam* brightness_;
};

class RifeMotionFxFactory : public OFX::PluginFactoryHelper<RifeMotionFxFactory> {
public:
    RifeMotionFxFactory()
        : OFX::PluginFactoryHelper<RifeMotionFxFactory>(kIdentifier, RMFX_VERSION_MAJOR, RMFX_VERSION_MINOR) {}

    void describe(OFX::ImageEffectDescriptor& desc) override {
        desc.setLabels(kName, kName, kName);
        desc.setPluginGrouping(kGroup);
        desc.setPluginDescription(kDescription);
        desc.addSupportedContext(OFX::eContextFilter);
        desc.addSupportedContext(OFX::eContextGeneral);
        desc.addSupportedBitDepth(OFX::eBitDepthFloat);
        desc.setSingleInstance(false);
        desc.setHostFrameThreading(false);
        desc.setSupportsMultiResolution(false);
        desc.setSupportsTiles(false);
        desc.setTemporalClipAccess(false);
        desc.setRenderTwiceAlways(false);
        desc.setSupportsMultipleClipPARs(false);
    }

    void describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum) override {
        OFX::ClipDescriptor* src = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
        src->addSupportedComponent(OFX::ePixelComponentRGBA);
        src->setTemporalClipAccess(false);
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
