// RIFE inference on the GPU through ncnn. Runs only in the worker process, never inside the host.
#pragma once

#include <memory>
#include <string>

class RIFE;

namespace rmfx {

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Loads a RIFE v4 model folder (flownet.param and flownet.bin). Returns an empty string, or what went wrong.
    std::string load(const std::wstring& modelFolder);

    // Frames are tightly packed 8-bit BGR, top row first. 0 < timestep < 1. Returns an empty string, or what went wrong.
    std::string interpolate(const unsigned char* frame0, const unsigned char* frame1, int width, int height, float timestep,
                            unsigned char* result) const;

    std::string gpuName() const;

private:
    std::unique_ptr<RIFE> rife_;
    int gpu_ = -1;
};

}  // namespace rmfx
