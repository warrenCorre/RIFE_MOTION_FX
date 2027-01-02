// Runs the plugin's worker client against fake_worker.exe, including everything that can go wrong with a worker.

#include "check.h"
#include "client/worker_client.h"
#include "worker/protocol.h"

#include <windows.h>

#include <functional>
#include <vector>

using rmfx::WorkerResult;
using rmfx::WorkerStatus;

namespace {

std::wstring g_program;

double now() {
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return 1000.0 * static_cast<double>(count.QuadPart) / static_cast<double>(frequency.QuadPart);
}

rmfx::WorkerSettings settings(const wchar_t* mode) {
    rmfx::WorkerSettings s;
    s.program = g_program;
    s.modelFolder = std::wstring(L"C:\\no such folder\\") + mode + L"\\";  // the space and last slash are part of the test
    return s;
}

struct Job {
    int width = 7, height = 3;
    unsigned char first = 10, second = 50;
    std::vector<unsigned char> result;

    WorkerResult run(rmfx::WorkerClient& client, const std::function<bool()>& cancelled = nullptr) {
        const size_t size = rmfx::protocol::pictureBytes(width, height);
        const std::vector<unsigned char> a(size, first), b(size, second);
        result.assign(size, 99);
        return client.interpolate({a.data(), b.data(), width, height, 0.25f}, result.data(), cancelled);
    }
    bool correct() const {
        const auto expected = static_cast<unsigned char>(first + (second - first) / 4);
        bool good = result[0] == 1 && result[1] == 2 && result[2] == 3;
        for (size_t i = 3; i < result.size(); ++i) good &= result[i] == expected;
        return good;
    }
    bool untouched() const { return result == std::vector<unsigned char>(result.size(), 99); }
};

bool isRunning(DWORD id) {
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, id);
    if (!process) return false;
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
}

void kill(DWORD id) {
    const HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id);
    CHECK(process != nullptr);
    TerminateProcess(process, 9);
    WaitForSingleObject(process, 5000);
    CloseHandle(process);
}

void worksAndChangesSize() {
    DWORD id = 0;
    {
        rmfx::WorkerClient client(settings(L"good"));
        CHECK(client.processId() == 0);  // started only when needed
        Job job;
        CHECK(job.run(client).status == WorkerStatus::ok && job.correct());
        id = client.processId();
        CHECK(id != 0 && isRunning(id));
        for (const int width : {1, 640, 64}) {
            job.width = width;
            job.first = static_cast<unsigned char>(width % 100);
            job.second = static_cast<unsigned char>(job.first + 100);
            CHECK(job.run(client).status == WorkerStatus::ok && job.correct());
        }
        CHECK(client.processId() == id);  // one process for all pictures
        job.width = 9000;
        CHECK(job.run(client).status == WorkerStatus::failed && client.processId() == id);
    }
    CHECK(!isRunning(id));
}

void killedWorkerIsReplaced() {
    rmfx::WorkerClient client(settings(L"good"));
    Job job;
    CHECK(job.run(client).status == WorkerStatus::ok);
    const DWORD id = client.processId();
    kill(id);
    CHECK(job.run(client).status == WorkerStatus::ok && job.correct());
    CHECK(client.processId() != id);
}

void killedDuringAFrame() {
    rmfx::WorkerClient client(settings(L"slow"));
    Job job;
    CHECK(job.run(client).status == WorkerStatus::ok);
    const DWORD id = client.processId();
    int asked = 0;
    CHECK(job.run(client, [&] {
                 if (++asked == 3) kill(id);
                 return false;
             }).status == WorkerStatus::ok);
    CHECK(asked >= 3 && job.correct() && client.processId() != id);
}

void failuresAreReported() {
    const struct {
        const wchar_t* mode;
        const char* error;
    } cases[] = {{L"always_crashes", "the RIFE worker stopped unexpectedly"},
                 {L"silent_failure", "the engine returned no picture"},
                 {L"no_model", "model file missing or empty"},
                 {L"load_crash", "the RIFE worker stopped while loading the model"},
                 {L"nonsense", "the RIFE worker stopped while loading the model"},
                 {L"long_nonsense", "the RIFE worker stopped while loading the model"}};
    for (const auto& c : cases) {
        rmfx::WorkerClient client(settings(c.mode));
        Job job;
        const WorkerResult r = job.run(client);
        CHECK(r.status == WorkerStatus::failed && r.error == c.error);
        if (r.error != c.error) std::printf("  %ls: '%s'\n", c.mode, r.error.c_str());
        CHECK(job.untouched() && client.processId() == 0);
    }
    rmfx::WorkerSettings missing = settings(L"good");
    missing.program += L".missing";
    rmfx::WorkerClient client(missing);
    Job job;
    CHECK(job.run(client).error == "cannot start the RIFE worker (Windows error 2)");
}

void oneErrorIsRetried() {
    rmfx::WorkerClient client(settings(L"error_on_second"));
    Job job;
    CHECK(job.run(client).status == WorkerStatus::ok);
    const DWORD id = client.processId();
    CHECK(job.run(client).status == WorkerStatus::ok && job.correct());
    CHECK(client.processId() != id);
}

void failedStartIsNotRepeatedForEveryFrame() {
    rmfx::WorkerSettings s = settings(L"slow_load");
    s.loadTimeoutMs = 300;
    s.startAgainAfterMs = 400;
    rmfx::WorkerClient client(s);
    Job job;
    CHECK(job.run(client).error == "loading the RIFE model took too long");
    double start = now();
    CHECK(job.run(client).error == "loading the RIFE model took too long");
    CHECK(now() - start < 100);
    Sleep(450);
    start = now();
    CHECK(job.run(client).status == WorkerStatus::failed);
    CHECK(now() - start >= 250);  // it did try again
}

void hangsEndWithATimeout() {
    for (const wchar_t* mode : {L"hangs", L"load_hangs"}) {
        rmfx::WorkerSettings s = settings(mode);
        s.frameTimeoutMs = 300;
        s.loadTimeoutMs = 1000;
        rmfx::WorkerClient client(s);
        Job job;
        const double start = now();
        const WorkerResult r = job.run(client);
        CHECK(r.status == WorkerStatus::failed && r.error.find("took too long") != std::string::npos);
        CHECK(now() - start < 2500 && client.processId() == 0);
    }
}

void cancelReturnsQuicklyAndKeepsTheWorker() {
    rmfx::WorkerClient client(settings(L"slow"));
    Job job;
    CHECK(job.run(client).status == WorkerStatus::ok);
    const DWORD id = client.processId();
    const double start = now();
    CHECK(job.run(client, [] { return true; }).status == WorkerStatus::cancelled);
    CHECK(now() - start < 300 && job.untouched());
    job.first = 100;  // must not get the cancelled picture
    job.second = 200;
    CHECK(job.run(client).status == WorkerStatus::ok && job.correct());
    CHECK(client.processId() == id);
}

void cancelWhileLoading() {
    rmfx::WorkerClient client(settings(L"slow_load"));
    Job job;
    CHECK(job.run(client, [] { return true; }).status == WorkerStatus::cancelled);
    const DWORD id = client.processId();
    CHECK(id != 0);
    CHECK(job.run(client).status == WorkerStatus::ok && job.correct() && client.processId() == id);
}

// The worker itself must survive, or cleanly refuse, messages that are not from our client.
void workerRefusesBadRequests() {
    namespace p = rmfx::protocol;
    const HANDLE memory = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 300, L"Local\\rmfx_test_memory");
    p::Request good = {p::kMagic, 5, 10, 10, 0.5f, L"Local\\rmfx_test_memory"};
    good.height = 3;  // 90 bytes per picture, 270 in all
    const auto changed = [&](const std::function<void(p::Request&)>& change) {
        p::Request r = good;
        change(r);
        return std::string(reinterpret_cast<const char*>(&r), sizeof r);
    };
    const struct {
        std::string message;
        const char* error;
    } cases[] = {
        {changed([](p::Request&) {}), ""},
        {"hello", "unknown request"},
        {std::string(5000, 'x'), "unknown request"},
        {changed([](p::Request& r) { r.magic = 1; }), "unknown request"},
        {changed([](p::Request& r) { r.width = -10; }), "unsupported picture size"},
        {changed([](p::Request& r) { r.width = r.height = 8192; }), "unsupported picture size"},
        {changed([](p::Request& r) { r.timestep = 1.0f; }), "timestep must be between 0 and 1"},
        {changed([](p::Request& r) { r.height = 3000; }), "cannot use the shared memory"},
        {changed([](p::Request& r) { r.memoryName[6] = L'X'; }), "cannot open the shared memory"},
        {changed([](p::Request& r) { std::fill(std::begin(r.memoryName), std::end(r.memoryName), L'x'); }), "bad memory name"},
    };
    int number = 0;
    for (const auto& c : cases) {
        const std::wstring name = L"\\\\.\\pipe\\rmfx_test_" + std::to_wstring(GetCurrentProcessId()) + std::to_wstring(number++);
        const HANDLE pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE, 1, 8192,
                                             8192, 0, nullptr);
        STARTUPINFOW startup = {};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION info = {};
        std::wstring command = L"\"" + g_program + L"\" " + name + L" good";
        CHECK(CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info));
        ConnectNamedPipe(pipe, nullptr);
        p::Reply reply = {};
        DWORD bytes = 0;
        CHECK(ReadFile(pipe, &reply, sizeof reply, &bytes, nullptr) && reply.ok && reply.id == 0);
        CHECK(WriteFile(pipe, c.message.data(), static_cast<DWORD>(c.message.size()), &bytes, nullptr));
        CHECK(ReadFile(pipe, &reply, sizeof reply, &bytes, nullptr));
        CHECK(std::string(reply.error) == c.error && (reply.ok != 0) == (c.error[0] == '\0'));
        if (std::string(reply.error) != c.error) std::printf("  wanted '%s', got '%s'\n", c.error, reply.error);
        CloseHandle(pipe);  // must end the worker, also when nothing was wrong
        CHECK(WaitForSingleObject(info.hProcess, 5000) == WAIT_OBJECT_0);
        CloseHandle(info.hProcess);
        CloseHandle(info.hThread);
    }
    CloseHandle(memory);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    g_program = argv[1];
    worksAndChangesSize();
    killedWorkerIsReplaced();
    killedDuringAFrame();
    failuresAreReported();
    oneErrorIsRetried();
    failedStartIsNotRepeatedForEveryFrame();
    hangsEndWithATimeout();
    cancelReturnsQuicklyAndKeepsTheWorker();
    cancelWhileLoading();
    workerRefusesBadRequests();
    std::printf("worker client: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
