// The plugin's side of the worker process: starts it, sends it pictures, and replaces it when it fails.
#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace rmfx {

struct WorkerSettings {
    std::wstring program;
    std::wstring modelFolder;
    unsigned loadTimeoutMs = 60000;  // the first load on a cold machine took 7 s
    unsigned frameTimeoutMs = 30000;  // about 0.7 s is normal for 1080p
    unsigned startAgainAfterMs = 5000;  // pause after a failed start, so that not every frame waits for another one
};

// Two neighbouring pictures, tightly packed 8-bit BGR, top row first.
struct PicturePair {
    const unsigned char* frame0;
    const unsigned char* frame1;
    int width;
    int height;
    float timestep;
};

enum class WorkerStatus { ok, cancelled, failed };

struct WorkerResult {
    WorkerStatus status;
    std::string error;  // for failed: what went wrong, without private paths
};

class WorkerClient {
public:
    explicit WorkerClient(WorkerSettings settings);
    ~WorkerClient();  // ends the worker
    WorkerClient(const WorkerClient&) = delete;
    WorkerClient& operator=(const WorkerClient&) = delete;

    // Writes width * height * 3 bytes to `result` on success only. Starts the worker when needed, and tries once more with a
    // new one if it breaks. `cancelled` is asked about 20 times a second, on the calling thread. One picture at a time:
    // other threads wait.
    WorkerResult interpolate(const PicturePair& pair, unsigned char* result, const std::function<bool()>& cancelled);

    unsigned long processId();  // 0 when no worker is running

private:
    struct Session;
    struct Memory;

    WorkerResult attempt(const PicturePair& pair, unsigned char* result, const std::function<bool()>& cancelled,
                         bool& tryAgain);

    const WorkerSettings settings_;
    std::mutex mutex_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<Memory> memory_;
    std::string startError_;
    unsigned long long startErrorTime_ = 0;
};

}  // namespace rmfx
