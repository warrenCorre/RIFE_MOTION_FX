// Answers one message over the named pipe given as its argument, then exits. It only shows that a plugin inside
// Resolve can start and talk to a helper process.

#include <windows.h>

#include <string>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    const HANDLE pipe = CreateFileW(argv[1], GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return 1;
    char question[8] = {};
    DWORD bytes = 0;
    bool ok = ReadFile(pipe, question, sizeof question - 1, &bytes, nullptr) != FALSE;
    if (ok) {
        const std::string answer = std::string("pong ") + question;
        ok = WriteFile(pipe, answer.data(), static_cast<DWORD>(answer.size()), &bytes, nullptr) != FALSE &&
             FlushFileBuffers(pipe) != FALSE;
    }
    CloseHandle(pipe);
    return ok ? 0 : 1;
}
