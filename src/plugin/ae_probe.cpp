// A test effect without RIFE. It slows the clip down by asking After Effects for other source frames, marks every picture so that a
// recording shows which composition frame it belongs to, and logs each call. docs/AFTER_EFFECTS.md says what it must prove.
#include "plugin/ae_probe_ids.h"

#include "core/argb.h"
#include "core/frame_code.h"
#include "core/retime.h"
#include "plugin/log.h"

#define PF_DEEP_COLOR_AWARE 1
#include "AEConfig.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_Macros.h"
#include "AE_PluginData.h"
#include "SPBasic.h"
#include "Param_Utils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {

using namespace rmfx;

enum Param { kInput, kSpeed, kClipFps, kParamCount };
enum Checkout { kFrame, kNextFrame };

static_assert(RMFX_VERSION == PF_VERSION(0, 1, 0, PF_Stage_DEVELOP, 1));
static_assert(RMFX_OUT_FLAGS == (PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_DEEP_COLOR_AWARE));
static_assert(RMFX_OUT_FLAGS2 == (PF_OutFlag2_SUPPORTS_SMART_RENDER | PF_OutFlag2_FLOAT_COLOR_AWARE |
                                  PF_OutFlag2_AUTOMATIC_WIDE_TIME_INPUT | PF_OutFlag2_I_MIX_GUID_DEPENDENCIES));

// Passed from the pre-render call to the render call of one frame.
struct Plan {
    A_long compFrame;
    SourcePosition position;
    PF_LRect full;
};

PF_Err globalSetup(const PF_InData* in_data, PF_OutData* out_data) {
    out_data->my_version = RMFX_VERSION;
    out_data->out_flags = RMFX_OUT_FLAGS;
    out_data->out_flags2 = RMFX_OUT_FLAGS2;
    logLine("setup api=%d.%d app=%lx", in_data->version.major, in_data->version.minor,
            static_cast<unsigned long>(in_data->appl_id));
    return PF_Err_NONE;
}

PF_Err paramsSetup(PF_InData* in_data, PF_OutData* out_data) {
    PF_ParamDef def;
    PF_ADD_FLOAT_SLIDERX("Speed %", 1, 1000, 1, 100, 100, PF_Precision_HUNDREDTHS, 0, 0, kSpeed);
    PF_ADD_FLOAT_SLIDERX("Clip Frame Rate (0 = composition)", 0, 240, 0, 60, 0, PF_Precision_THOUSANDTHS, 0, 0, kClipFps);
    out_data->num_params = kParamCount;
    return PF_Err_NONE;
}

PF_Err readSlider(PF_InData* in_data, Param index, double& value) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    const PF_Err err =
        PF_CHECKOUT_PARAM(in_data, index, in_data->current_time, in_data->time_step, in_data->time_scale, &def);
    if (err) return err;
    value = def.u.fs_d.value;
    return PF_CHECKIN_PARAM(in_data, &def);
}

PF_Err preRender(PF_InData* in_data, PF_PreRenderExtra* extra) {
    double speed = 100.0, clipFps = 0.0;
    PF_Err err = readSlider(in_data, kSpeed, speed);
    if (!err) err = readSlider(in_data, kClipFps, clipFps);
    if (err) return err;

    const A_long step = std::max<A_long>(std::labs(in_data->time_step), 1);
    const double compFps = static_cast<double>(in_data->time_scale) / step;
    if (clipFps <= 0.0) clipFps = compFps;

    auto plan = std::make_unique<Plan>();
    plan->compFrame = static_cast<A_long>(std::lround(static_cast<double>(in_data->current_time) / step));
    plan->position = sourcePosition({in_data->current_time, in_data->time_scale}, speed, clipFps);

    // RIFE will need whole pictures, so ask for the whole layer and not only for the visible part.
    PF_RenderRequest request = extra->input->output_request;
    const PF_LRect wanted = request.rect;
    const auto scaled = [](A_long size, const PF_RationalScale& scale) {
        return scale.den ? static_cast<A_long>(std::ceil(static_cast<double>(size) * scale.num / scale.den)) : size;
    };
    request.rect.left = std::min<A_long>(wanted.left, 0);
    request.rect.top = std::min<A_long>(wanted.top, 0);
    request.rect.right = std::max(wanted.right, scaled(in_data->width, in_data->downsample_x));
    request.rect.bottom = std::max(wanted.bottom, scaled(in_data->height, in_data->downsample_y));
    request.channel_mask = PF_ChannelMask_ARGB;

    PF_CheckoutResult result[2] = {};
    const int count = plan->position.fraction > 0.0 ? 2 : 1;
    for (int i = 0; i < count && !err; ++i) {
        const HostTime time = middleOfFrame(plan->position.frame + i, clipFps);
        err = extra->cb->checkout_layer(in_data->effect_ref, kInput, kFrame + i, &request, time.value,
                                        static_cast<A_long>(std::lround(time.scale / clipFps)), time.scale, &result[i]);
    }
    logLine("pre comp=%ld time=%ld step=%ld local_step=%ld total=%ld scale=%lu speed=%.3f clip_fps=%.3f source=%d+%.4f "
            "wanted=%ld,%ld,%ld,%ld got=%ld,%ld,%ld,%ld next=%ld,%ld,%ld,%ld layer=%ldx%ld down=%ld/%lu bits=%d err=%ld",
            plan->compFrame, in_data->current_time, in_data->time_step, in_data->local_time_step, in_data->total_time,
            in_data->time_scale, speed, clipFps, plan->position.frame, plan->position.fraction, wanted.left, wanted.top,
            wanted.right, wanted.bottom, result[0].result_rect.left, result[0].result_rect.top, result[0].result_rect.right,
            result[0].result_rect.bottom, result[1].result_rect.left, result[1].result_rect.top, result[1].result_rect.right,
            result[1].result_rect.bottom, in_data->width, in_data->height, in_data->downsample_x.num,
            in_data->downsample_x.den, extra->input->bitdepth, static_cast<long>(err));
    if (err) return err;

    // The picture depends on the time, also where the source frame stays the same. This puts that into After Effects' cache key.
    if (extra->cb->GuidMixInPtr) {
        const A_long key[] = {plan->compFrame, plan->position.frame,
                              static_cast<A_long>(std::lround(plan->position.fraction * 1e6))};
        err = extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof(key), key);
        if (err) return err;
    }

    plan->full = result[0].max_result_rect;
    extra->output->result_rect = result[0].result_rect;
    extra->output->max_result_rect = result[0].max_result_rect;
    extra->output->flags = PF_RenderOutputFlag_RETURNS_EXTRA_PIXELS;
    extra->output->pre_render_data = plan.release();
    extra->output->delete_pre_render_data_func = [](void* data) { delete static_cast<Plan*>(data); };
    return PF_Err_NONE;
}

bool depthOf(const PF_InData* in_data, const PF_EffectWorld* world, ArgbDepth& depth) {
    SPBasicSuite* basic = in_data->pica_basicP;
    const void* suite = nullptr;
    if (basic->AcquireSuite(kPFWorldSuite, kPFWorldSuiteVersion2, &suite) || !suite) return false;
    PF_PixelFormat format = PF_PixelFormat_INVALID;
    const PF_Err err = static_cast<const PF_WorldSuite2*>(suite)->PF_GetPixelFormat(world, &format);
    basic->ReleaseSuite(kPFWorldSuite, kPFWorldSuiteVersion2);
    if (err) return false;
    switch (format) {
        case PF_PixelFormat_ARGB32: depth = ArgbDepth::k8; return true;
        case PF_PixelFormat_ARGB64: depth = ArgbDepth::k16; return true;
        case PF_PixelFormat_ARGB128: depth = ArgbDepth::kFloat; return true;
        default: return false;
    }
}

ArgbImage imageOf(const PF_EffectWorld& world, ArgbDepth depth) {
    return {world.data, world.rowbytes, world.width, world.height, world.origin_x, world.origin_y, depth};
}

// The frame number drawn into the probe clip, as proof of which source frame really came.
int readCode(const ArgbImage& image) {
    std::vector<float> rgba(static_cast<std::size_t>(image.width) * image.height * 4);
    if (rgba.empty()) return kNoCode;
    argbToRgba(image, rgba.data());
    const int rowBytes = image.width * 4 * static_cast<int>(sizeof(float));
    const float* bottomRow = rgba.data() + static_cast<std::size_t>(image.height - 1) * image.width * 4;
    return readFrameCode({bottomRow, -rowBytes, {0, 0, image.width, image.height}});
}

// At the top: the composition frame as the same kind of strip, and below it a bar as long as the position between two frames.
void mark(const ArgbImage& image, const Plan& plan) {
    using namespace frame_code;
    const int width = plan.full.right - plan.full.left, height = plan.full.bottom - plan.full.top;
    const int left = plan.full.left, top = plan.full.top;
    const int y1 = top + static_cast<int>(kBottom * height), y2 = top + static_cast<int>(kTop * height);
    for (int cell = 0; cell < kCells; ++cell) {
        fillArgb(image, left + (kFirstColumn + cell) * width / kColumns, y1,
                 left + (kFirstColumn + cell + 1) * width / kColumns, y2, frameCodeCell(plan.compFrame & 1023, cell));
    }
    const int y3 = y2 + height / 50;
    fillArgb(image, left, y2, left + width, y3, false);
    fillArgb(image, left, y2, left + static_cast<int>(plan.position.fraction * width), y3, true);
}

PF_Err smartRender(PF_InData* in_data, PF_SmartRenderExtra* extra) {
    const Plan* plan = static_cast<const Plan*>(extra->input->pre_render_data);
    if (!plan) return PF_Err_INTERNAL_STRUCT_DAMAGED;
    PF_EffectWorld *frame = nullptr, *next = nullptr, *output = nullptr;
    PF_Err err = extra->cb->checkout_layer_pixels(in_data->effect_ref, kFrame, &frame);
    if (!err && plan->position.fraction > 0.0) {
        err = extra->cb->checkout_layer_pixels(in_data->effect_ref, kNextFrame, &next);
    }
    if (!err) err = extra->cb->checkout_output(in_data->effect_ref, &output);
    if (err || !output || !output->data) {
        logLine("render comp=%ld err=%ld output=%d", plan->compFrame, static_cast<long>(err), output != nullptr);
        return err;
    }

    ArgbDepth depth = ArgbDepth::k8;
    if (!depthOf(in_data, output, depth)) return PF_Err_BAD_CALLBACK_PARAM;
    const ArgbImage target = imageOf(*output, depth);
    int code = kNoCode, nextCode = kNoCode;
    if (frame && frame->data) {
        const ArgbImage source = imageOf(*frame, depth);
        copyArgb(source, target);
        code = readCode(source);
    } else {
        copyArgb({nullptr, 0, 0, 0, 0, 0, depth}, target);
    }
    if (next && next->data) nextCode = readCode(imageOf(*next, depth));
    mark(target, *plan);
    logLine("render comp=%ld source=%d+%.4f code=%d next_code=%d in=%ldx%ld@%ld,%ld out=%ldx%ld@%ld,%ld bits=%d",
            plan->compFrame, plan->position.frame, plan->position.fraction, code, nextCode, frame ? frame->width : 0,
            frame ? frame->height : 0, frame ? frame->origin_x : 0, frame ? frame->origin_y : 0, output->width,
            output->height, output->origin_x, output->origin_y, extra->input->bitdepth);
    return PF_Err_NONE;
}

}  // namespace

extern "C" __declspec(dllexport) PF_Err EffectMain(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[],
                                                   PF_LayerDef*, void* extra) {
    // No exception may reach After Effects.
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:
                strcpy_s(out_data->return_msg, RMFX_NAME " 0.1: a test effect that shows and logs source frames. It has no RIFE yet.");
                return PF_Err_NONE;
            case PF_Cmd_GLOBAL_SETUP: return globalSetup(in_data, out_data);
            case PF_Cmd_PARAMS_SETUP: return paramsSetup(in_data, out_data);
            case PF_Cmd_SMART_PRE_RENDER: return preRender(in_data, static_cast<PF_PreRenderExtra*>(extra));
            case PF_Cmd_SMART_RENDER: return smartRender(in_data, static_cast<PF_SmartRenderExtra*>(extra));
            default: logLine("command %ld", static_cast<long>(cmd)); return PF_Err_NONE;
        }
    } catch (const std::bad_alloc&) {
        return PF_Err_OUT_OF_MEMORY;
    } catch (...) {
        return PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
}

extern "C" __declspec(dllexport) PF_Err PluginDataEntryFunction2(PF_PluginDataPtr plugin, PF_PluginDataCB2 callback, SPBasicSuite*,
                                                                 const char*, const char*) {
    const auto text = [](const char* s) { return reinterpret_cast<const A_u_char*>(s); };
    return callback(plugin, text(RMFX_NAME), text(RMFX_MATCH_NAME), text(RMFX_CATEGORY), text("EffectMain"), 'eFKT',
                    PF_AE_PLUG_IN_VERSION, PF_AE_PLUG_IN_SUBVERS, 8, text(RMFX_URL));
}
