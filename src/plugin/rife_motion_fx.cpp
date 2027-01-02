// RIFE Motion FX: fills in the frames of a clip that Resolve slows down at a constant speed (Mode 1 in
// docs/ARCHITECTURE.md). Also records what Resolve gives the plugin (see probe.h).

#include "core/drawings.h"
#include "core/frame_code.h"
#include "core/frames.h"
#include "core/timing.h"
#include "plugin/media.h"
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
#include <stdexcept>
#include <string>

namespace {

namespace probe = rmfx::probe;

// Saved in the user's Resolve projects: changing the identifier orphans existing uses of the effect.
constexpr char kIdentifier[] = "com.github.warrencorre.RIFEMotionFX";
constexpr char kName[] = "RIFE Motion FX";
constexpr char kGroup[] = "RIFE Motion FX";
constexpr char kDescription[] =
    "Makes slow motion smooth with RIFE. Slow the clip with Change Clip Speed, set Retime Process to Nearest, and enter the "
    "same speed here. Works at one constant forward speed; ramps and reverse show Resolve's own frames.";
constexpr char kParamSpeed[] = "speedPercent";
constexpr char kParamClipRate[] = "clipFrameRate";
constexpr char kParamOtherRate[] = "otherFrameRate";
constexpr char kParamHolds[] = "smoothHolds";
constexpr char kParamReach[] = "probeReach";

constexpr double kFromFile = -1.0, kOther = -2.0;
// The order is saved in projects: add new entries at the end only. 0 is the timeline's own rate.
constexpr struct {
    const char* label;
    double fps;
} kClipRates[] = {{"Same as timeline", 0.0}, {"23.976", 24000.0 / 1001}, {"24", 24.0},  {"25", 25.0},
                  {"29.97", 30000.0 / 1001}, {"30", 30.0},               {"48", 48.0},  {"50", 50.0},
                  {"59.94", 60000.0 / 1001}, {"60", 60.0},               {"100", 100.0}, {"119.88", 120000.0 / 1001},
                  {"120", 120.0},
                  {"Automatic (from the file)", kFromFile}, {"Other (enter below)", kOther}};
constexpr int kDefaultRate = 13;
static_assert(kClipRates[kDefaultRate].fps == kFromFile);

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
          speed_(fetchDoubleParam(kParamSpeed)),
          clipRate_(fetchChoiceParam(kParamClipRate)),
          otherRate_(fetchDoubleParam(kParamOtherRate)),
          smoothHolds_(fetchBooleanParam(kParamHolds)),
          reach_(fetchIntParam(kParamReach)) {}

    void getFramesNeeded(const OFX::FramesNeededArguments& args, OFX::FramesNeededSetter& frames) override {
        const int reach = reach_->getValueAtTime(args.time);
        const bool holds = smoothHolds_->getValueAtTime(args.time);
        frames.setFramesNeeded(*source_, {args.time - std::max(reach, holds ? rmfx::kLookBack : 0),
                                          args.time + std::max(reach, holds ? rmfx::kLookAhead : 1)});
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
        const Speed speed = clipSpeed(args.time);
        const Shown shown = show(args, *src, speed, out);
        // After a cancel the host ignores the picture.
        if (shown.what == What::failed || shown.what == What::cancelled) {
            rmfx::copyPixels(view(*src), out, toRect(args.renderWindow));
        }
        record(args, *src, active.count, speed, shown, start);
        dst.reset();  // the host may act on the message before this returns
        src.reset();
        if (shown.what == What::failed) report(shown.error);
    }

private:
    enum class What { original, next, same, generated, cached, beforeCut, cancelled, failed };
    struct Shown {
        What what;
        double timestep;
        std::string error;
        rmfx::Span span = {0, 1};  // the source frames it lies between, counted from the one Resolve shows
    };
    static const char* name(What what) {
        constexpr const char* kNames[] = {"original", "next", "same", "generated", "cached", "before_cut", "cancelled", "failed"};
        return kNames[static_cast<int>(what)];
    }

    struct Speed {
        double step;     // source frames per timeline frame
        double clipFps;  // 0: taken to be the timeline's
        bool unreadable = false;  // the rate should have come from the file
    };

    Speed clipSpeed(double time) {
        int choice = 0;
        clipRate_->getValueAtTime(time, choice);
        const double speed = speed_->getValueAtTime(time);
        double fps = choice >= 0 && choice < static_cast<int>(std::size(kClipRates)) ? kClipRates[choice].fps : 0.0;
        if (fps == 0.0) return {rmfx::sourceStep(speed, 0.0, 0.0), 0.0};
        if (fps == kFromFile && speed == 100.0) return {1.0, 0.0};  // not set up yet
        const double timelineFps = source_->getFrameRate();
        if (fps == kOther) fps = otherRate_->getValueAtTime(time);
        if (fps == kFromFile) {
            const std::optional<rmfx::MediaRate> media = rmfx::mediaRate(sourceFile());
            if (!media) return {rmfx::sourceStep(speed, 0.0, 0.0), 0.0, true};
            fps = rmfx::chooseClipRate(*media, speed, timelineFps, rangeFrames());
        }
        return {rmfx::sourceStep(speed, fps, timelineFps), fps};
    }

    std::string sourceFile() { return probe::readString(getPropertySet().propSetHandle(), kOfxImageEffectPropSrcFilePath); }

    // The length of the whole slowed media file, also when the clip is trimmed. 0 when the host does not say.
    double rangeFrames() {
        try {
            const OfxRangeD range = source_->getFrameRange();
            return range.max - range.min + 1.0;
        } catch (...) {
            return 0.0;
        }
    }

    // Decides which picture belongs here and writes it, except when it returns `failed` or `cancelled`.
    Shown show(const OFX::RenderArguments& args, const OFX::Image& src, const Speed& speed, const rmfx::MutableImage& out) {
        const rmfx::Rect window = toRect(args.renderWindow);
        const auto original = [&] {
            rmfx::copyPixels(view(src), out, window);
            return Shown{What::original, 0.0, {}};
        };
        // At normal speed every frame is an original. This is also how the effect arrives on a clip that is already slow,
        // before the speed is entered, and that is no reason to complain.
        if (speed.step == 1.0) return original();
        int sourceFrame = 0;
        if (!probe::readInt(probe::currentInArgs(), kOfxImageEffectPropSrcFrame, sourceFrame)) {
            return {What::failed, 0.0, "Resolve did not say which source frame it shows"};
        }
        const rmfx::Placement p = rmfx::placeFrame(args.time, speed.step, sourceFrame);
        if (p.place == rmfx::Place::wrongSpeed) {
            return {What::failed, 0.0,
                    speed.unreadable
                        ? "the speed entered does not match the clip, or the clip's frame rate differs from the timeline and could not be read "
                          "from its file. Enter the speed from Change Clip Speed, and choose the clip's rate under Clip Frame Rate. "
                          "Ramps and reverse do not work yet"
                        : "the speed entered does not match the clip. Enter the speed from Change Clip Speed, and set Clip Frame Rate to "
                          "Automatic or to the clip's own rate. Ramps and reverse do not work yet"};
        }
        try {
            const bool smooth = smoothHolds_->getValueAtTime(args.time);
            if (p.place == rmfx::Place::onFrame && !smooth) return original();
            const rmfx::Span span = smooth ? findSpan(args.time, src, sourceFrame) : rmfx::Span{0, 1};
            if (p.place == rmfx::Place::onFrame && span.from == 0) return original();
            if (p.place == rmfx::Place::onNextFrame && span.to <= 1) {
                rmfx::copyPixels(view(*fetchSource(args.time + 1)), out, window);
                return {What::next, 0.0, {}, span};
            }
            if (span.from == span.to) {
                rmfx::copyPixels(view(src), out, window);
                return {What::beforeCut, 0.0, {}, span};
            }
            const double position = p.place == rmfx::Place::onNextFrame ? 1.0 : p.timestep;
            const double timestep = (position - span.from) / (span.to - span.from);
            const std::unique_ptr<OFX::Image> first = span.from == 0 ? nullptr : fetchSource(args.time + span.from);
            const std::unique_ptr<OFX::Image> second = fetchSource(args.time + span.to);
            const rmfx::InterpolationResult result =
                rmfx::interpolateImages(view(first ? *first : src), view(*second), static_cast<float>(timestep), out, window,
                                        [this] { return abort(); });
            switch (result.outcome) {
                case rmfx::Outcome::generated: return {What::generated, timestep, {}, span};
                case rmfx::Outcome::cached: return {What::cached, timestep, {}, span};
                case rmfx::Outcome::same: return {What::same, timestep, {}, span};
                case rmfx::Outcome::cancelled: return {What::cancelled, timestep, {}, span};
                case rmfx::Outcome::failed: break;
            }
            return {What::failed, timestep, result.error, span};
        } catch (...) {
            return {What::failed, p.timestep, "not enough memory, or a source frame near this one could not be read"};
        }
    }

    std::unique_ptr<OFX::Image> fetchSource(double time) {
        std::unique_ptr<OFX::Image> image(source_->fetchImage(time));
        if (!image || !image->getPixelData() || !isFloatRgba(*image)) throw std::runtime_error("no source frame");
        return image;
    }

    // Looks at the source frames nearby. Keeps only small copies of them: eleven 1080p frames would be 350 MB.
    rmfx::Span findSpan(double time, const OFX::Image& src, int sourceFrame) {
        rmfx::Thumbnail known[rmfx::kLookBack + rmfx::kLookAhead + 1];
        const auto thumbnail = [&](int offset) -> const rmfx::Thumbnail& {
            rmfx::Thumbnail& t = known[offset + rmfx::kLookBack];
            if (t.width == 0) t = rmfx::makeThumbnail(view(offset == 0 ? src : *fetchSource(time + offset)));
            return t;
        };
        return rmfx::movementSpan(
            [&](int i) { return rmfx::compareFrames(thumbnail(i), thumbnail(i + 1)); }, sourceFrame);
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
            std::string text = "RIFE Motion FX shows original frames: " + error + ".";
            for (size_t i = 0; (i = text.find('%', i)) != std::string::npos; i += 2) text.insert(i, 1, '%');  // a printf format
            sendMessage(OFX::Message::eMessageError, "", text);
        } catch (...) {
            // The host has no messages. The log has it.
        }
    }

    void record(const OFX::RenderArguments& args, const OFX::Image& src, int activeRenders, const Speed& speed,
                const Shown& shown, double start) {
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
            .add("step", speed.step)
            .add("clip_fps", speed.clipFps)
            .add("rate_unreadable", speed.unreadable)
            .add("timestep", shown.timestep)
            .add("from", shown.span.from)
            .add("to", shown.span.to)
            .add("shown", name(shown.what))
            .add("shown_ms", probe::milliseconds() - start);
        if (!shown.error.empty()) line.add("error", '"' + shown.error + '"');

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
    OFX::DoubleParam* speed_;
    OFX::ChoiceParam* clipRate_;
    OFX::DoubleParam* otherRate_;
    OFX::BooleanParam* smoothHolds_;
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
        OFX::DoubleParamDescriptor* speed = desc.defineDoubleParam(kParamSpeed);
        speed->setLabels("Speed %", "Speed %", "Speed %");
        speed->setScriptName(kParamSpeed);
        speed->setHint("The speed entered in Change Clip Speed. Change both together. 100 leaves the picture unchanged.");
        speed->setDefault(100.0);
        speed->setRange(0.01, 100.0);
        speed->setDisplayRange(1.0, 100.0);
        speed->setIncrement(1.0);
        speed->setDigits(2);
        speed->setDoubleType(OFX::eDoubleTypePlain);
        speed->setAnimates(false);
        page->addChild(*speed);

        OFX::ChoiceParamDescriptor* rate = desc.defineChoiceParam(kParamClipRate);
        rate->setLabels("Clip Frame Rate", "Clip Frame Rate", "Clip Frame Rate");
        rate->setScriptName(kParamClipRate);
        rate->setHint("The rate the clip was recorded at. Automatic reads it from MP4 and MOV files; for other files "
                      "it takes the timeline's rate, so choose the clip's rate here if that differs.");
        for (const auto& choice : kClipRates) rate->appendOption(choice.label);
        rate->setDefault(kDefaultRate);
        rate->setAnimates(false);
        page->addChild(*rate);

        OFX::DoubleParamDescriptor* other = desc.defineDoubleParam(kParamOtherRate);
        other->setLabels("Other Frame Rate", "Other Frame Rate", "Other Frame Rate");
        other->setScriptName(kParamOtherRate);
        other->setHint("Used only when Clip Frame Rate is set to Other.");
        other->setDefault(30.0);
        other->setRange(1.0, 1000.0);
        other->setDisplayRange(1.0, 240.0);
        other->setIncrement(1.0);
        other->setDigits(3);
        other->setDoubleType(OFX::eDoubleTypePlain);
        other->setAnimates(false);
        page->addChild(*other);

        OFX::BooleanParamDescriptor* holds = desc.defineBooleanParam(kParamHolds);
        holds->setLabels("Smooth Held Drawings", "Smooth Held Drawings", "Smooth Held Drawings");
        holds->setScriptName(kParamHolds);
        holds->setHint("For anime, which shows most drawings for 2 or 3 frames. Spreads each movement over that whole time, and "
                       "never blends across a cut. This changes the timing of the animation.");
        holds->setDefault(false);
        holds->setAnimates(false);
        page->addChild(*holds);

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
