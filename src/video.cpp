#include "video.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <crt_externs.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace viewer {

Video::Video(const std::string &output, int width, int height, int fps) : file(output) {
    const char *override_path = std::getenv("VIEWER_FFMPEG");
    const std::string program = override_path && *override_path ? override_path : "ffmpeg";
    if (program != "ffmpeg" && !hg::IsPathAbsolute(program))
        throw std::runtime_error("VIEWER_FFMPEG must be an absolute executable path.");
    std::vector<std::string> args{program, "-hide_banner", "-loglevel", "error", "-nostdin", "-n",
        "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", std::to_string(width) + "x" + std::to_string(height),
        "-framerate", std::to_string(fps), "-i", "pipe:0", "-an", "-vf",
        "scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p,"
        "setparams=range=limited:color_primaries=bt709:color_trc=iec61966-2-1:colorspace=bt709",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "18", "-movflags", "+faststart", "-f", "mp4", file};
    const char *launch_error = "Cannot launch FFmpeg. Install it on PATH or set VIEWER_FFMPEG to its absolute path.";
#ifdef _WIN32
    // The only nonconstant arguments are file paths and validated integers.
    std::wstring command;
    for (const auto &arg : args) {
        if (arg.find('"') != std::string::npos) throw std::runtime_error("Invalid quote in FFmpeg path.");
        command += L"\"" + hg::utf8_to_wchar(arg) + L"\" ";
    }
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE read_end;
    if (!CreatePipe(&read_end, &input, &security, 0)) throw std::runtime_error("Cannot create the video pipe.");
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = read_end;
    startup.hStdOutput = startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child{};
    const auto name = hg::utf8_to_wchar(program);
    const bool started = SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) &&
        CreateProcessW(program == "ffmpeg" ? nullptr : name.c_str(), &command[0], nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child);
    CloseHandle(read_end);
    if (!started) {
        CloseHandle(input);
        throw std::runtime_error(launch_error);
    }
    CloseHandle(child.hThread);
    process = child.hProcess;
#else
    std::vector<char *> argv;
    for (auto &arg : args) argv.push_back(&arg[0]);
    argv.push_back(nullptr);
    int ends[2];
    if (pipe(ends)) throw std::runtime_error("Cannot create the video pipe.");
    posix_spawn_file_actions_t actions;
    const bool initialized = posix_spawn_file_actions_init(&actions) == 0;
    const bool started = initialized && !fcntl(ends[1], F_SETNOSIGPIPE, 1)
        && !posix_spawn_file_actions_adddup2(&actions, ends[0], STDIN_FILENO)
        && !posix_spawn_file_actions_adddup2(&actions, STDERR_FILENO, STDOUT_FILENO)
        && !posix_spawn_file_actions_addclose(&actions, ends[1])
        && !posix_spawnp(&process, program.c_str(), &actions, nullptr, argv.data(), *_NSGetEnviron());
    if (initialized) posix_spawn_file_actions_destroy(&actions);
    close(ends[0]);
    if (!started) {
        close(ends[1]);
        throw std::runtime_error(launch_error);
    }
    input = ends[1];
#endif
}

void Video::write_frame(const uint8_t *rgba, size_t bytes) {
    while (bytes) {
#ifdef _WIN32
        DWORD n;
        if (!WriteFile(input, rgba, DWORD(bytes), &n, nullptr) || !n)
#else
        const auto n = write(input, rgba, bytes);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0)
#endif
            throw std::runtime_error("FFmpeg closed its input while encoding. Check stderr and libx264 support.");
        bytes -= size_t(n);
        rgba += n;
    }
}

bool Video::close_pipe() {
#ifdef _WIN32
    if (!process) return true;
    CloseHandle(input);
    DWORD code = 1;
    const bool ok = WaitForSingleObject(process, INFINITE) == WAIT_OBJECT_0 && GetExitCodeProcess(process, &code) && !code;
    CloseHandle(process);
    process = nullptr;
    return ok;
#else
    if (process == -1) return true;
    close(input);
    int status;
    pid_t rc;
    do { rc = waitpid(process, &status, 0); } while (rc < 0 && errno == EINTR);
    process = -1;
    return rc > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

void Video::finish() {
    if (!close_pipe() || hg::GetFileInfo(file.c_str()).size == 0)
        throw std::runtime_error("FFmpeg failed to finalize the MP4. Check stderr, libx264 and free disk space.");
}

Video::~Video() { close_pipe(); }

} // namespace viewer
