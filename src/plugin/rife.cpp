#include "plugin/rife.h"

#include "core/frames.h"
#include "plugin/paths.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <vector>

namespace rmfx {
namespace {

// The client is replaced when the model folder changes. Never destroyed at process exit, when it is not safe to wait;
// Windows ends the worker then.
struct Shared {
    std::mutex mutex;
    std::wstring modelFolder;
    std::shared_ptr<WorkerClient> client;
};
Shared& shared() {
    static Shared* const instance = new Shared;
    return *instance;
}

// The first line of model_folder.txt in our data folder, written by scripts/set_model.ps1 as UTF-8.
std::wstring readModelFolder() {
    std::ifstream file(std::filesystem::path(dataFolder()) / L"model_folder.txt");
    std::string line;
    if (!std::getline(file, line)) return {};
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    std::wstring wide(line.size(), L'\0');
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line.data(), static_cast<int>(line.size()),
                                           wide.data(), static_cast<int>(wide.size()));
    wide.resize(static_cast<size_t>(length));
    return wide;
}

std::shared_ptr<WorkerClient> currentClient() {
    const std::wstring folder = readModelFolder();
    if (folder.empty()) return nullptr;
    Shared& s = shared();
    const std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.client || s.modelFolder != folder) {
        WorkerSettings settings;
        settings.program = bundleFile(L"rife_worker.exe");
        settings.modelFolder = folder;
        s.client = std::make_shared<WorkerClient>(settings);
        s.modelFolder = folder;
    }
    return s.client;
}

bool sameBounds(const Rect& a, const Rect& b) { return a.x1 == b.x1 && a.y1 == b.y1 && a.x2 == b.x2 && a.y2 == b.y2; }

}  // namespace

WorkerResult interpolateImages(const ConstImage& before, const ConstImage& after, float timestep, const MutableImage& dst,
                               const Rect& window, const std::function<bool()>& cancelled) {
    if (!sameBounds(before.bounds, after.bounds)) return {WorkerStatus::failed, "the two source frames differ in size"};
    const int width = before.bounds.x2 - before.bounds.x1, height = before.bounds.y2 - before.bounds.y1;
    if (width < 1 || height < 1) return {WorkerStatus::failed, "the source frame is empty"};
    const std::shared_ptr<WorkerClient> client = currentClient();
    if (!client) return {WorkerStatus::failed, "no RIFE model folder is set; run scripts\\set_model.ps1"};

    const size_t size = static_cast<size_t>(width) * static_cast<size_t>(height) * 3;
    std::vector<unsigned char> frame0(size), frame1(size), result(size);
    toBgr8(before, frame0.data());
    toBgr8(after, frame1.data());
    const WorkerResult outcome =
        client->interpolate({frame0.data(), frame1.data(), width, height, timestep}, result.data(), cancelled);
    if (outcome.status == WorkerStatus::ok) fromBgr8(result.data(), before, after, timestep, dst, window);
    return outcome;
}

void stopWorker() {
    Shared& s = shared();
    const std::lock_guard<std::mutex> lock(s.mutex);
    s.client.reset();
}

}  // namespace rmfx
