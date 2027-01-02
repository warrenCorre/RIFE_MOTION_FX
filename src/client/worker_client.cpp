#include "client/worker_client.h"

#include "worker/protocol.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>

namespace rmfx {
namespace {

using Cancelled = std::function<bool()>;

constexpr unsigned kConnectTimeoutMs = 10000;
constexpr unsigned kWriteTimeoutMs = 5000;

struct Handle {
    HANDLE value = nullptr;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { reset(nullptr); }
    void reset(HANDLE next) {
        if (*this) CloseHandle(value);
        value = next;
    }
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
};

// Unique within this Windows session.
std::wstring uniqueName(const wchar_t* prefix) {
    static std::atomic<unsigned> next{1};
    return prefix + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(next++);
}

WorkerResult failed(const std::string& error) { return {WorkerStatus::failed, error}; }
std::string windowsError(const char* what) { return std::string(what) + " (Windows error " + std::to_string(GetLastError()) + ")"; }

// A backslash before the closing quote would escape it.
std::wstring quoted(std::wstring path) {
    while (!path.empty() && (path.back() == L'\\' || path.back() == L'/')) path.pop_back();
    return L"\"" + path + L"\"";
}

}  // namespace

struct WorkerClient::Memory {
    Handle handle;
    unsigned char* view = nullptr;
    std::size_t size = 0;
    std::wstring name = uniqueName(L"Local\\rife_motion_fx_");

    explicit Memory(std::size_t bytes) {
        handle.reset(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(bytes >> 32),
                                        static_cast<DWORD>(bytes & 0xffffffff), name.c_str()));
        if (!handle || GetLastError() == ERROR_ALREADY_EXISTS) return;
        view = static_cast<unsigned char*>(MapViewOfFile(handle.value, FILE_MAP_WRITE, 0, 0, bytes));
        if (view) size = bytes;
    }
    ~Memory() {
        if (view) UnmapViewOfFile(view);
    }
};

// One run of the worker process.
struct WorkerClient::Session {
    enum class Wait { ok, cancelled, timeout, broken };

    Handle job, process, pipe, event;
    DWORD id = 0;
    bool loaded = false;
    ULONGLONG waitingSince = 0;  // when the model load or the latest request started
    std::uint32_t lastRequest = 0;
    bool replyOwed = false;  // true after a cancelled wait: the worker is still busy and will answer

    ~Session() {
        if (process) {
            TerminateProcess(process.value, 1);
            WaitForSingleObject(process.value, 2000);  // so that its memory is free before another one starts
        }
    }

    // Starts the worker and waits until it has connected, not until the model is loaded.
    std::string start(const WorkerSettings& settings) {
        const std::wstring name = uniqueName(L"\\\\.\\pipe\\rife_motion_fx_");
        pipe.reset(CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                    PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 0,
                                    nullptr));
        event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!pipe || !event) return windowsError("cannot create a pipe for the RIFE worker");

        // With this the worker also ends if the host itself crashes, even while it is busy.
        job.reset(CreateJobObjectW(nullptr, nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (job) SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof limits);

        STARTUPINFOW startup = {};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION info = {};
        std::wstring command = quoted(settings.program) + L" " + name + L" " + quoted(settings.modelFolder);
        if (!CreateProcessW(settings.program.c_str(), command.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &startup, &info)) {
            return windowsError("cannot start the RIFE worker");
        }
        process.reset(info.hProcess);
        id = info.dwProcessId;
        if (job) AssignProcessToJobObject(job.value, process.value);
        ResumeThread(info.hThread);
        CloseHandle(info.hThread);

        waitingSince = GetTickCount64();
        OVERLAPPED operation = begin();
        DWORD bytes = 0;
        const BOOL connected = ConnectNamedPipe(pipe.value, &operation);
        if (connected || GetLastError() != ERROR_PIPE_CONNECTED) {
            if (finish(operation, connected, bytes, waitingSince + kConnectTimeoutMs, nullptr) != Wait::ok) {
                return "the RIFE worker did not connect";
            }
        }
        ULONG client = 0;
        if (!GetNamedPipeClientProcessId(pipe.value, &client) || client != id) return "another program answered as the RIFE worker";
        return {};
    }

    Wait read(protocol::Reply& reply, ULONGLONG deadline, const Cancelled& cancelled) {
        OVERLAPPED operation = begin();
        DWORD bytes = 0;
        const BOOL done = ReadFile(pipe.value, &reply, sizeof reply, nullptr, &operation);
        const Wait wait = finish(operation, done, bytes, deadline, cancelled);
        if (wait != Wait::ok) return wait;
        reply.error[sizeof reply.error - 1] = '\0';
        return bytes == sizeof reply && reply.magic == protocol::kMagic ? Wait::ok : Wait::broken;
    }

    Wait write(const protocol::Request& request) {
        OVERLAPPED operation = begin();
        DWORD bytes = 0;
        const BOOL done = WriteFile(pipe.value, &request, sizeof request, nullptr, &operation);
        return finish(operation, done, bytes, GetTickCount64() + kWriteTimeoutMs, nullptr);
    }

private:
    OVERLAPPED begin() {
        ResetEvent(event.value);
        OVERLAPPED operation = {};
        operation.hEvent = event.value;
        return operation;
    }

    // Waits for a pipe operation. It never leaves one running, because Windows would write into memory we have given up.
    Wait finish(OVERLAPPED& operation, BOOL started, DWORD& bytes, ULONGLONG deadline, const Cancelled& cancelled) {
        if (!started && GetLastError() != ERROR_IO_PENDING) return Wait::broken;
        const HANDLE signals[] = {event.value, process.value};
        for (;;) {
            const ULONGLONG now = GetTickCount64();
            const DWORD pause = now < deadline ? static_cast<DWORD>(std::min<ULONGLONG>(50, deadline - now)) : 0;
            const DWORD signal = WaitForMultipleObjects(2, signals, FALSE, pause);
            Wait outcome = Wait::broken;  // the process has ended
            if (signal == WAIT_OBJECT_0) {
                return GetOverlappedResult(pipe.value, &operation, &bytes, FALSE) ? Wait::ok : Wait::broken;
            }
            if (signal == WAIT_TIMEOUT) {
                if (cancelled && cancelled()) outcome = Wait::cancelled;
                else if (now >= deadline) outcome = Wait::timeout;
                else continue;
            }
            CancelIoEx(pipe.value, &operation);
            // The operation may have finished just before it was cancelled.
            return GetOverlappedResult(pipe.value, &operation, &bytes, TRUE) ? Wait::ok : outcome;
        }
    }
};

WorkerClient::WorkerClient(WorkerSettings settings) : settings_(std::move(settings)) {}
WorkerClient::~WorkerClient() = default;

unsigned long WorkerClient::processId() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return session_ ? session_->id : 0;
}

WorkerResult WorkerClient::interpolate(const PicturePair& pair, unsigned char* result, const Cancelled& cancelled) {
    if (!protocol::validSize(pair.width, pair.height)) return failed("the picture is too large for RIFE");
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!startError_.empty() && GetTickCount64() - startErrorTime_ < settings_.startAgainAfterMs) return failed(startError_);
    startError_.clear();

    bool tryAgain = false;
    WorkerResult outcome = attempt(pair, result, cancelled, tryAgain);
    if (tryAgain) {
        session_.reset();
        outcome = attempt(pair, result, cancelled, tryAgain);
    }
    if (outcome.status == WorkerStatus::failed) session_.reset();
    return outcome;
}

WorkerResult WorkerClient::attempt(const PicturePair& pair, unsigned char* result, const Cancelled& cancelled,
                                   bool& tryAgain) {
    using Wait = Session::Wait;
    tryAgain = false;
    const auto startFailed = [&](const std::string& error) {
        startError_ = error;
        startErrorTime_ = GetTickCount64();
        return failed(error);
    };
    if (!session_) {
        session_ = std::make_unique<Session>();
        const std::string error = session_->start(settings_);
        if (!error.empty()) return startFailed(error);
    }
    Session& session = *session_;
    protocol::Reply reply = {};
    if (!session.loaded) {
        switch (session.read(reply, session.waitingSince + settings_.loadTimeoutMs, cancelled)) {
            case Wait::ok: break;
            case Wait::cancelled: return {WorkerStatus::cancelled, {}};  // it goes on loading for the next frame
            case Wait::timeout: return startFailed("loading the RIFE model took too long");
            case Wait::broken: return startFailed("the RIFE worker stopped while loading the model");
        }
        if (!reply.ok) return startFailed(reply.error);
        session.loaded = true;
    }

    // From here on a new worker may do better, except after a time-out: another long wait would not help.
    const auto broken = [&](Wait wait) {
        if (wait == Wait::timeout) return failed("RIFE took too long for one frame");
        tryAgain = true;
        return failed("the RIFE worker stopped unexpectedly");
    };
    if (session.replyOwed) {
        const Wait wait = session.read(reply, session.waitingSince + settings_.frameTimeoutMs, cancelled);
        if (wait == Wait::cancelled) return {WorkerStatus::cancelled, {}};
        if (wait != Wait::ok) return broken(wait);
        session.replyOwed = false;
    }

    // The worker is idle now, so the shared memory is ours.
    const std::size_t size = protocol::pictureBytes(pair.width, pair.height);
    if (!memory_ || memory_->size < size * 3) {
        memory_.reset();
        memory_ = std::make_unique<Memory>(size * 3);
        if (!memory_->view) {
            memory_.reset();
            return failed("not enough memory for the pictures");
        }
    }
    std::memcpy(memory_->view, pair.frame0, size);
    std::memcpy(memory_->view + size, pair.frame1, size);
    protocol::Request request = {};
    request.magic = protocol::kMagic;
    request.id = ++session.lastRequest;
    request.width = pair.width;
    request.height = pair.height;
    request.timestep = pair.timestep;
    memory_->name.copy(request.memoryName, std::size(request.memoryName) - 1);
    session.waitingSince = GetTickCount64();
    if (const Wait wait = session.write(request); wait != Wait::ok) return broken(wait);

    const Wait wait = session.read(reply, session.waitingSince + settings_.frameTimeoutMs, cancelled);
    if (wait == Wait::cancelled) {
        session.replyOwed = true;
        return {WorkerStatus::cancelled, {}};
    }
    if (wait != Wait::ok) return broken(wait);
    if (!reply.ok) {
        tryAgain = true;
        return failed(reply.error);
    }
    if (reply.id != request.id) return broken(Wait::broken);
    std::memcpy(result, memory_->view + size * 2, size);
    return {WorkerStatus::ok, {}};
}

}  // namespace rmfx
