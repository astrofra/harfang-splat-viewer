#include "trainer_process.h"

#include <chrono>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <foundation/string.h>
#else
#include <cerrno>
#include <csignal>
#include <crt_externs.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace viewer {
namespace {

#ifdef _WIN32
struct Handle {
    HANDLE value = nullptr;
    void reset() {
        if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value);
        value = nullptr;
    }
    ~Handle() { reset(); }
};

struct Child {
    Handle reader, process, job;
    bool running = false;
    void launch(const std::string &exe, const std::vector<std::string> &args, const std::string &cwd) {
        const auto program = hg::utf8_to_wchar(exe);
        std::wstring command = L"\"" + program + L"\"";
        // Only fixed switches, local names and validated decimal integers ever follow argv[0].
        for (const auto &arg : args) {
            if (arg != "-I" && (arg.empty() || arg.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") != std::string::npos))
                throw std::runtime_error("Invalid OpenSplat argument.");
            command += L" " + hg::utf8_to_wchar(arg);
        }
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle writer, input;
        input.value = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        if (input.value == INVALID_HANDLE_VALUE || !CreatePipe(&reader.value, &writer.value, &sa, 0) ||
            !SetHandleInformation(reader.value, HANDLE_FLAG_INHERIT, 0))
            throw std::runtime_error("Cannot redirect OpenSplat output.");
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = writer.value;
        si.StartupInfo.hStdInput = input.value;
        HANDLE handles[] = {input.value, writer.value};
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<unsigned char> storage(bytes);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        const auto directory = hg::utf8_to_wchar(cwd);
        if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes))
            throw std::runtime_error("Cannot initialize OpenSplat handles.");
        PROCESS_INFORMATION pi{};
        // A Windows venv launcher spawns the actual interpreter. Cancellation must
        // stop both before the temporary reconstruction directory is removed.
        const bool python = !args.empty() && args.front() == "-I";
        const bool ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            handles, sizeof(handles), nullptr, nullptr) &&
            CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, TRUE,
                EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | (python ? CREATE_SUSPENDED : 0),
                nullptr, directory.c_str(), &si.StartupInfo, &pi);
        const auto code = GetLastError();
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!ok) throw std::runtime_error("Cannot launch worker. Windows error " + std::to_string(code));
        process.value = pi.hProcess;
        Handle thread;
        thread.value = pi.hThread;
        running = true;
        if (python) {
            job.value = CreateJobObjectW(nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if (!job.value || !SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
                !AssignProcessToJobObject(job.value, process.value) || ResumeThread(thread.value) == DWORD(-1))
                throw std::runtime_error("Cannot start the reconstruction process group.");
        }
    }

    size_t read_chunk(char *buffer, size_t size) {
        DWORD available = 0, received = 0;
        if (!PeekNamedPipe(reader.value, nullptr, 0, nullptr, &available, nullptr) || !available) return 0;
        return ReadFile(reader.value, buffer, DWORD(size), &received, nullptr) ? received : 0;
    }
    bool finished(int64_t &code) {
        const auto wait = WaitForSingleObject(process.value, 0);
        if (wait == WAIT_TIMEOUT) return false;
        DWORD status = 1;
        if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(process.value, &status))
            throw std::runtime_error("Cannot read OpenSplat status.");
        running = false;
        code = status;
        return true;
    }
    ~Child() {
        if (running) {
            if (job.value) TerminateJobObject(job.value, 1);
            TerminateProcess(process.value, 1);
            WaitForSingleObject(process.value, INFINITE);
            // The launcher can exit while the interpreter still holds SQLite files.
            if (job.value) {
                JOBOBJECT_BASIC_ACCOUNTING_INFORMATION stats{};
                for (int attempt = 0; attempt < 200; ++attempt) {
                    if (!QueryInformationJobObject(job.value, JobObjectBasicAccountingInformation, &stats,
                        sizeof(stats), nullptr) || !stats.ActiveProcesses) break;
                    Sleep(10);
                }
            }
        }
    }
};
#else
struct Child {
    int reader = -1;
    pid_t pid = -1;
    void launch(const std::string &exe, const std::vector<std::string> &args, const std::string &cwd) {
        std::vector<char *> argv{const_cast<char *>(exe.c_str())};
        for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
        argv.push_back(nullptr);
        int ends[2];
        if (pipe(ends)) throw std::runtime_error("Cannot redirect OpenSplat output.");
        reader = ends[0];
        posix_spawn_file_actions_t actions;
        const bool initialized = !posix_spawn_file_actions_init(&actions);
        pid_t child = -1;
        const bool ok = initialized && !fcntl(reader, F_SETFL, O_NONBLOCK) &&
            !posix_spawn_file_actions_addchdir_np(&actions, cwd.c_str()) &&
            !posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) &&
            !posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO) &&
            !posix_spawn_file_actions_adddup2(&actions, ends[1], STDERR_FILENO) &&
            !posix_spawn_file_actions_addclose(&actions, ends[1]) &&
            !posix_spawn_file_actions_addclose(&actions, reader) &&
            !posix_spawn(&child, exe.c_str(), &actions, nullptr, argv.data(), *_NSGetEnviron());
        if (initialized) posix_spawn_file_actions_destroy(&actions);
        close(ends[1]);
        if (!ok) throw std::runtime_error("Cannot launch OpenSplat. Check executable permissions.");
        pid = child;
    }
    size_t read_chunk(char *buffer, size_t size) {
        const auto count = read(reader, buffer, size);
        return count > 0 ? size_t(count) : 0;
    }
    bool finished(int64_t &code) {
        int status = 0;
        const auto result = waitpid(pid, &status, WNOHANG);
        if (!result || (result < 0 && errno == EINTR)) return false;
        pid = -1;
        if (result < 0) throw std::runtime_error("Cannot wait for OpenSplat.");
        code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        return true;
    }
    ~Child() {
        if (pid > 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
        if (reader >= 0) close(reader);
    }
};
#endif
} // namespace

int64_t trainer_process(const std::string &exe, const std::vector<std::string> &args, const std::string &cwd,
        const std::atomic<bool> &cancel, int timeout, const std::function<void(const char *, size_t)> &receive) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(timeout);
    if (cancel) throw std::runtime_error("Canceled.");
    Child child;
    child.launch(exe, args, cwd);
    char buffer[8192];
    int64_t code = -1;
    bool exited = false;
    for (;;) {
        if (cancel) throw std::runtime_error("Canceled.");
        if (timeout && Clock::now() >= deadline)
            throw std::runtime_error("OpenSplat probe timed out after " + std::to_string(timeout) + " seconds.");
        const size_t n = child.read_chunk(buffer, sizeof(buffer));
        if (n) receive(buffer, n);
        else if (exited) return code;
        else std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (!exited) exited = child.finished(code);
    }
}

} // namespace viewer
