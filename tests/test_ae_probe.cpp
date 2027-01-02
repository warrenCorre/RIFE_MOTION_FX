// Loads the finished plug-in and plays the part of After Effects: a clip with frame numbers, whose source frames the effect asks for.
// It shows that our side follows the rules in the SDK headers, not how After Effects itself behaves.
#include "check.h"
#include "core/argb.h"
#include "core/frame_code.h"
#include "plugin/ae_probe_ids.h"

#define PF_DEEP_COLOR_AWARE 1
#include "AEConfig.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_PluginData.h"
#include "SPBasic.h"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace rmfx;

namespace {

double g_speed, g_clipFps, g_realFps;
ArgbDepth g_depth;
int g_width, g_height;
std::vector<PF_ParamDef> g_params;
std::string g_key;
int g_open = 0;  // parameters and suites not given back

struct World {
    std::vector<char> pixels;
    PF_EffectWorld world = {};
    void make() {
        const int pixel = g_depth == ArgbDepth::k8 ? 4 : g_depth == ArgbDepth::k16 ? 8 : 16;
        world.width = g_width;
        world.height = g_height;
        world.rowbytes = g_width * pixel + 32;
        pixels.assign(static_cast<std::size_t>(world.rowbytes) * g_height, 0x11);
        world.data = reinterpret_cast<PF_PixelPtr>(pixels.data());
    }
    ArgbImage image() const { return {world.data, world.rowbytes, world.width, world.height, 0, 0, g_depth}; }
};
std::map<A_long, World> g_checkouts;
World g_output;

void paintSource(World& world, int frame) {
    using namespace frame_code;
    world.make();
    fillArgb(world.image(), 0, 0, g_width, g_height, false);
    for (int cell = 0; cell < kCells; ++cell) {
        fillArgb(world.image(), (kFirstColumn + cell) * g_width / kColumns, g_height - static_cast<int>(kTop * g_height + 0.999),
                 (kFirstColumn + cell + 1) * g_width / kColumns, g_height - static_cast<int>(kBottom * g_height),
                 frameCodeCell(frame, cell));
    }
}

int readOutput(bool top) {
    std::vector<float> rgba(static_cast<std::size_t>(g_width) * g_height * 4);
    argbToRgba(g_output.image(), rgba.data());
    const int rowBytes = g_width * 16;
    const float* bottomRow = rgba.data() + static_cast<std::size_t>(g_height - 1) * g_width * 4;
    const Rect bounds = {0, 0, g_width, g_height};
    return readFrameCode(top ? ConstImage{rgba.data(), rowBytes, bounds} : ConstImage{bottomRow, -rowBytes, bounds});
}

PF_Err addParam(PF_ProgPtr, PF_ParamIndex, PF_ParamDefPtr def) {
    g_params.push_back(*def);
    return PF_Err_NONE;
}
PF_Err checkoutParam(PF_ProgPtr, PF_ParamIndex index, A_long, A_long, A_u_long, PF_ParamDef* def) {
    *def = g_params.at(static_cast<std::size_t>(index) - 1);
    def->u.fs_d.value = index == 1 ? g_speed : g_clipFps;
    ++g_open;
    return PF_Err_NONE;
}
PF_Err checkinParam(PF_ProgPtr, PF_ParamDef*) {
    --g_open;
    return PF_Err_NONE;
}
PF_Err checkoutLayer(PF_ProgPtr, PF_ParamIndex index, A_long id, const PF_RenderRequest* request, A_long time, A_long step,
                     A_u_long scale, PF_CheckoutResult* result) {
    CHECK(index == 0 && g_checkouts.count(id) == 0 && step > 0);
    CHECK(request->rect.left == 0 && request->rect.right == g_width && request->rect.bottom == g_height);
    paintSource(g_checkouts[id], static_cast<int>(std::floor(static_cast<double>(time) / scale * g_realFps)));
    result->result_rect = result->max_result_rect = {0, 0, g_width, g_height};
    return PF_Err_NONE;
}
PF_Err mixKey(PF_ProgPtr, A_u_long size, const void* data) {
    g_key.append(static_cast<const char*>(data), size);
    return PF_Err_NONE;
}
PF_Err checkoutPixels(PF_ProgPtr, A_long id, PF_EffectWorld** world) {
    CHECK(g_checkouts.count(id) == 1);
    *world = &g_checkouts[id].world;
    return PF_Err_NONE;
}
PF_Err checkoutOutput(PF_ProgPtr, PF_EffectWorld** world) {
    *world = &g_output.world;
    return PF_Err_NONE;
}
PF_Err pixelFormat(const PF_EffectWorld*, PF_PixelFormat* format) {
    *format = g_depth == ArgbDepth::k8    ? PF_PixelFormat_ARGB32
              : g_depth == ArgbDepth::k16 ? PF_PixelFormat_ARGB64
                                          : PF_PixelFormat_ARGB128;
    return PF_Err_NONE;
}
PF_WorldSuite2 g_worldSuite = {nullptr, nullptr, pixelFormat};
SPErr acquireSuite(const char* name, int32 version, const void** suite) {
    if (std::strcmp(name, kPFWorldSuite) != 0 || version != kPFWorldSuiteVersion2) return 1;
    *suite = &g_worldSuite;
    ++g_open;
    return 0;
}
SPErr releaseSuite(const char*, int32) {
    --g_open;
    return 0;
}

std::string g_registered;
A_Err registered(PF_PluginDataPtr, const A_u_char* name, const A_u_char* match, const A_u_char* category, const A_u_char* entry,
                 A_long kind, A_long major, A_long minor, A_long, const A_u_char*) {
    CHECK(kind == 'eFKT' && major == PF_AE_PLUG_IN_VERSION && minor == PF_AE_PLUG_IN_SUBVERS);
    for (const A_u_char* text : {name, match, category, entry}) g_registered += std::string(reinterpret_cast<const char*>(text)) + '|';
    return 0;
}

// The resource must hold the same names and flags as the code.
void testResource(HMODULE module) {
    std::string data;
    EnumResourceNamesW(module, L"PIPL", [](HMODULE m, LPCWSTR type, LPWSTR name, LONG_PTR out) -> BOOL {
        const HRSRC found = FindResourceW(m, name, type);
        *reinterpret_cast<std::string*>(out) =
            std::string(static_cast<const char*>(LockResource(LoadResource(m, found))), SizeofResource(m, found));
        return FALSE;
    }, reinterpret_cast<LONG_PTR>(&data));
    CHECK(!data.empty());
    for (const char* text : {RMFX_NAME, RMFX_MATCH_NAME, RMFX_CATEGORY, "EffectMain"}) CHECK(data.find(text) != std::string::npos);
    for (const int number : {RMFX_OUT_FLAGS, RMFX_OUT_FLAGS2, RMFX_VERSION}) {
        CHECK(data.find(std::string(reinterpret_cast<const char*>(&number), 4)) != std::string::npos);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const HMODULE module = argc == 2 ? LoadLibraryA(argv[1]) : nullptr;
    CHECK(module);
    if (!module) return 1;
    using EntryPoint = PF_Err (*)(PF_Cmd, PF_InData*, PF_OutData*, PF_ParamDef**, PF_LayerDef*, void*);
    const auto effect = reinterpret_cast<EntryPoint>(GetProcAddress(module, "EffectMain"));
    const auto describe = reinterpret_cast<PluginDataEntryFunction2Ptr>(GetProcAddress(module, "PluginDataEntryFunction2"));
    CHECK(effect && describe);
    if (!effect || !describe) return 1;
    testResource(module);
    CHECK(describe(nullptr, registered, nullptr, "test", "1") == 0);
    CHECK(g_registered == RMFX_NAME "|" RMFX_MATCH_NAME "|" RMFX_CATEGORY "|EffectMain|");

    SPBasicSuite basic = {};
    basic.AcquireSuite = acquireSuite;
    basic.ReleaseSuite = releaseSuite;
    PF_InData in = {};
    in.inter.add_param = addParam;
    in.inter.checkout_param = checkoutParam;
    in.inter.checkin_param = checkinParam;
    in.pica_basicP = &basic;
    PF_OutData out = {};
    CHECK(effect(PF_Cmd_GLOBAL_SETUP, &in, &out, nullptr, nullptr, nullptr) == 0);
    CHECK(out.out_flags == RMFX_OUT_FLAGS && out.out_flags2 == RMFX_OUT_FLAGS2 && out.my_version == RMFX_VERSION);
    CHECK(effect(PF_Cmd_PARAMS_SETUP, &in, &out, nullptr, nullptr, nullptr) == 0);
    CHECK(out.num_params == 3 && g_params.size() == 2 && g_params[0].u.fs_d.dephault == 100);

    struct Case {
        double speed, clipSetting, realFps;
        ArgbDepth depth;
        int width, height, down;
    };
    for (const Case& c : {Case{25, 0, 24, ArgbDepth::k8, 1920, 1080, 1}, Case{51, 0, 24, ArgbDepth::k16, 960, 540, 2},
                          Case{100, 30, 30, ArgbDepth::kFloat, 640, 360, 3}, Case{100, 0, 24, ArgbDepth::k8, 640, 360, 1}}) {
        g_speed = c.speed;
        g_clipFps = c.clipSetting;
        g_realFps = c.realFps;
        g_depth = c.depth;
        g_width = c.width;
        g_height = c.height;
        std::map<std::string, int> keys;
        for (int n = 0; n < 24; ++n) {
            g_checkouts.clear();
            g_key.clear();
            in.time_scale = 24 * 1024;
            in.time_step = in.local_time_step = 1024;
            in.current_time = n * 1024;
            in.width = c.width * c.down;
            in.height = c.height * c.down;
            in.downsample_x = in.downsample_y = {1, static_cast<A_u_long>(c.down)};
            PF_PreRenderInput preInput = {};
            preInput.output_request.rect = {0, 0, 100, 50};  // only a part is visible
            PF_PreRenderOutput preOutput = {};
            PF_PreRenderCallbacks preCallbacks = {checkoutLayer, mixKey};
            PF_PreRenderExtra pre = {&preInput, &preOutput, &preCallbacks};
            CHECK(effect(PF_Cmd_SMART_PRE_RENDER, &in, &out, nullptr, nullptr, &pre) == 0);
            const double position = n * c.speed / 100 * c.realFps / 24;
            const int source = static_cast<int>(std::floor(position + 1e-6));
            CHECK(g_checkouts.size() == (position - source > 1e-6 ? 2u : 1u));
            CHECK(preOutput.result_rect.right == c.width && preOutput.pre_render_data && preOutput.delete_pre_render_data_func);
            ++keys[g_key];

            g_output.make();
            PF_SmartRenderInput input = {};
            input.pre_render_data = preOutput.pre_render_data;
            PF_SmartRenderCallbacks callbacks = {checkoutPixels, nullptr, checkoutOutput};
            PF_SmartRenderExtra render = {&input, &callbacks};
            CHECK(effect(PF_Cmd_SMART_RENDER, &in, &out, nullptr, nullptr, &render) == 0);
            CHECK(readOutput(false) == source);
            CHECK(readOutput(true) == n);
            preOutput.delete_pre_render_data_func(preOutput.pre_render_data);
        }
        CHECK(keys.size() == 24);  // every composition frame is a picture of its own
    }
    CHECK(g_open == 0);
    FreeLibrary(module);
    return g_failures != 0;
}
