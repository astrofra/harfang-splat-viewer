#include "reducer.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <crt_externs.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>

namespace viewer {

void run_reducer(const std::string &executable, const std::string &directory, uint32_t target,
    uint32_t degree, const std::atomic<bool> &canceled) {
    if (!hg::IsFile(executable.c_str()))
        throw std::runtime_error("GaussSimplify is missing. Reinstall the viewer or choose Uniform.");
    // Match the quality options used by HARFANG's gsplatc, including disabled opacity pruning.
    const std::vector<std::string> flags = {"--target", std::to_string(target), "--prune-threshold", "0",
        "--sh-degree", std::to_string(degree), "--metric", "appearance", "--opacity-mode", "coverage"};
#ifdef _WIN32
    // Keep only ASCII filenames in the tool's argv, even under a Unicode TEMP path.
    const auto program = hg::utf8_to_wchar(executable);
    std::wstring command = L"\"" + program + L"\" input.ply output.ply";
    for (const auto &flag : flags)
        command += L" " + hg::utf8_to_wchar(flag);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
            nullptr, hg::utf8_to_wchar(directory).c_str(), &startup, &process))
        throw std::runtime_error("Cannot launch GaussSimplify. Windows error " + std::to_string(GetLastError()));
    CloseHandle(process.hThread);
    DWORD wait;
    while ((wait = WaitForSingleObject(process.hProcess, 25)) == WAIT_TIMEOUT && !canceled) {}
    if (wait != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, INFINITE);
    }
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
#else
    std::vector<std::string> args{executable, hg::PathJoin(directory, "input.ply"), hg::PathJoin(directory, "output.ply")};
    args.insert(args.end(), flags.begin(), flags.end());
    std::vector<char *> argv;
    for (auto &arg : args) argv.push_back(&arg[0]);
    argv.push_back(nullptr);
    pid_t pid;
    const auto log = hg::PathJoin(directory, "reducer.log");
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions))
        throw std::runtime_error("Cannot prepare the GaussSimplify process.");
    const int error = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600)
        || posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO)
        || posix_spawn(&pid, executable.c_str(), &actions, nullptr, argv.data(), *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&actions);
    if (error) throw std::runtime_error("Cannot launch GaussSimplify. Check the installed helper and its permissions.");
    int status;
    for (;;) {
        const auto result = waitpid(pid, &status, WNOHANG);
        if (result == pid) break;
        if (result < 0 && errno != EINTR) throw std::runtime_error("Cannot wait for GaussSimplify.");
        if (canceled) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if (!WIFEXITED(status)) throw std::runtime_error("GaussSimplify stopped unexpectedly.");
    const int code = WEXITSTATUS(status);
    if (code != 0) {
        const auto details = hg::FileToString(log.c_str(), true);
        if (!details.empty())
            throw std::runtime_error("GaussSimplify failed.\n" + details.substr(details.size() > 500 ? details.size() - 500 : 0));
    }
#endif
    if (code != 0 && !canceled)
        throw std::runtime_error("GaussSimplify failed with exit code " + std::to_string(code) + ".");
}

} // namespace viewer
