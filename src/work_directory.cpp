#include "work_directory.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <mach-o/dyld.h>
#endif
#include <foundation/dir.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <vector>

namespace viewer {

std::string application_directory() {
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, &path[0], DWORD(path.size()));
    if (size == 0 || size >= path.size()) return {};
    path.resize(size);
    return hg::GetFilePath(hg::wchar_to_utf8(path));
#else
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> path(size);
    if (_NSGetExecutablePath(path.data(), &size) != 0) return {};
    return hg::GetFilePath(hg::GetAbsolutePath(path.data()));
#endif
}

std::string temp_root() {
#ifdef _WIN32
    wchar_t path[MAX_PATH + 1];
    const auto length = GetTempPathW(MAX_PATH + 1, path);
    if (!length || length > MAX_PATH) throw std::runtime_error("Cannot locate the temporary folder.");
    return hg::wchar_to_utf8(path);
#else
    const char *path = std::getenv("TMPDIR");
    return path && *path ? path : "/tmp";
#endif
}

WorkDirectory::WorkDirectory(const std::string &parent) {
    std::random_device random;
    for (int attempt = 0; attempt < 8; ++attempt) {
        path = hg::PathJoin(parent, ".splat-workbench-" + std::to_string(random()) + "-" + std::to_string(random()));
        if (hg::MkDir(path.c_str(), 0700)) return;
    }
    throw std::runtime_error("Cannot create a working folder in " + parent + ". Check write permissions.");
}

WorkDirectory::~WorkDirectory() {
    if (path.empty()) return;
#ifdef _WIN32
    // SQLite file mappings can outlive a terminated reconstruction worker briefly.
    for (int i = 0; i < 20; ++i) {
        if (hg::RmTree(path.c_str(), false)) return;
        Sleep(25);
    }
#endif
    hg::RmTree(path.c_str());
}
std::string WorkDirectory::file(const std::string &name) const { return hg::PathJoin(path, name); }

// Atomic publication of a new file also protects the original through symlinks and hard links.
bool publish(const std::string &from, const std::string &to) {
#ifdef _WIN32
    return MoveFileW(hg::utf8_to_wchar(from).c_str(), hg::utf8_to_wchar(to).c_str()) != 0;
#else
    return renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0;
#endif
}

} // namespace viewer
