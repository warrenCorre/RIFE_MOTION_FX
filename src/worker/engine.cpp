#include "worker/engine.h"

#include <exception>
#include <filesystem>

#include "gpu.h"
#include "rife.h"

namespace rmfx {

Engine::Engine() { ncnn::create_gpu_instance(); }

Engine::~Engine() {
    rife_.reset();
    ncnn::destroy_gpu_instance();
}

std::string Engine::load(const std::wstring& modelFolder) {
    rife_.reset();
    // The upstream loader does not report a missing or cut-off file, and builds paths in a 256-character buffer.
    if (modelFolder.size() > 200) return "model folder path is too long";
    for (const wchar_t* name : {L"flownet.param", L"flownet.bin"}) {
        std::error_code error;
        const auto size = std::filesystem::file_size(std::filesystem::path(modelFolder) / name, error);
        if (error || size == 0) return "model file missing or empty";
    }
    gpu_ = ncnn::get_default_gpu_index();
    if (gpu_ < 0 || gpu_ >= ncnn::get_gpu_count()) return "no Vulkan GPU found";
    rife_ = std::make_unique<RIFE>(gpu_, false, false, false, 1, false, true);
    try {
        if (rife_->load(modelFolder) == 0) return {};
    } catch (const std::exception&) {
        // Our copy of the upstream code throws when ncnn rejects a file (see CMakeLists.txt).
    }
    rife_.reset();
    return "the model files are damaged or not supported";
}

std::string Engine::interpolate(const unsigned char* frame0, const unsigned char* frame1, int width, int height, float timestep,
                                unsigned char* result) const {
    if (!rife_) return "no model loaded";
    if (!frame0 || !frame1 || !result || width < 1 || height < 1) return "invalid frame";
    if (!(timestep > 0.0f && timestep < 1.0f)) return "timestep must be between 0 and 1";
    const auto wrap = [&](const unsigned char* data) {
        return ncnn::Mat(width, height, const_cast<unsigned char*>(data), size_t{3}, 3);
    };
    ncnn::Mat out = wrap(result);
    if (rife_->process(wrap(frame0), wrap(frame1), timestep, out) != 0) return "inference failed";
    return out.data == result ? std::string() : "inference returned another buffer";
}

std::string Engine::gpuName() const { return gpu_ < 0 ? std::string() : ncnn::get_gpu_info(gpu_).device_name(); }

}  // namespace rmfx
