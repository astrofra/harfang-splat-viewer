#include "training_files.h"
#include "opensplat.h"
#include "work_directory.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/clonefile.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif
#include <engine/gaussian_splat_data.h>
#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <foundation/string.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace viewer {

std::string resolved_path(const std::string &path) {
    if (path.empty() || path.find('\0') != std::string::npos) return {};
#ifdef _WIN32
    HANDLE file = CreateFileW(native_name(path).c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    std::wstring name(32768, 0);
    const auto count = GetFinalPathNameByHandleW(file, &name[0], DWORD(name.size()), FILE_NAME_NORMALIZED);
    CloseHandle(file);
    if (!count || count >= name.size()) return {};
    name.resize(count);
    if (name.compare(0, 8, L"\\\\?\\UNC\\") == 0) name = L"\\\\" + name.substr(8);
    else if (name.compare(0, 4, L"\\\\?\\") == 0) name.erase(0, 4);
    auto result = hg::wchar_to_utf8(name);
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
#else
    return hg::GetAbsolutePath(path);
#endif
}

bool within_tree(const std::string &root, const std::string &path) {
    if (root.empty() || path.empty()) return false;
#ifdef _WIN32
    const auto p = native_name(path), r = native_name(root);
    return p.size() >= r.size() && CompareStringOrdinal(r.data(), int(r.size()), p.data(), int(r.size()), TRUE) == CSTR_EQUAL &&
        (p.size() == r.size() || r.back() == '/' || p[r.size()] == '/');
#else
    return path.compare(0, root.size(), root) == 0 &&
        (path.size() == root.size() || root.back() == '/' || path[root.size()] == '/');
#endif
}

void check_destination(const std::string &project, const std::string &destination) {
    if (!hg::IsPathAbsolute(destination) || !hg::ends_with(destination, ".ply", hg::insensitive))
        throw std::runtime_error("Select a new .ply file outside the project.");
    const auto root = resolved_path(project), parent = resolved_path(hg::GetFilePath(destination));
    if (root.empty() || parent.empty() || !hg::IsDir(parent.c_str()))
        throw std::runtime_error("Choose existing project and output folders.");
    if (within_tree(root, parent)) throw std::runtime_error("Save the PLY outside the project folder.");
    const auto normalized = hg::tolower(parent) + "/";
    if (normalized.find("/assets_compiled/") != std::string::npos || normalized.find(".app/") != std::string::npos)
        throw std::runtime_error("Choose a folder outside the application and its compiled assets.");
    if (hg::Exists(destination.c_str())) throw std::runtime_error("Choose a new filename. This destination already exists.");
}

namespace {
struct Disk {
    uint64_t free, volume;
};
Disk disk(const std::string &dir) {
#ifdef _WIN32
    auto name = native_name(dir + "/");
    ULARGE_INTEGER available;
    wchar_t volume[MAX_PATH];
    DWORD id;
    if (GetDiskFreeSpaceExW(name.c_str(), &available, nullptr, nullptr) &&
        GetVolumePathNameW(name.c_str(), volume, MAX_PATH) &&
        GetVolumeInformationW(volume, nullptr, 0, &id, nullptr, nullptr, nullptr, 0))
        return {available.QuadPart, id};
#else
    struct stat st{};
    struct statvfs space{};
    if (stat(dir.c_str(), &st) == 0 && statvfs(dir.c_str(), &space) == 0)
        return {uint64_t(space.f_bavail) * space.f_frsize, uint64_t(st.st_dev)};
#endif
    throw std::runtime_error("Cannot check free space in " + dir);
}
} // namespace

void check_space(const TrainingRequest &r, const ProjectInfo &info) {
    const auto dest = disk(resolved_path(hg::GetFilePath(r.destination)));
    const auto temp = disk(resolved_path(temp_root()));
    // Both the raw trainer result and the RDF output coexist during conversion.
    const auto needed = info.input_bytes + 2 * info.output_bytes + (dest.volume == temp.volume ? info.preview_bytes : 0);
    if (dest.free < needed || temp.free < info.preview_bytes)
        throw std::runtime_error("Insufficient free space for staged inputs, PLY and HGS2. Lower the budget or free disk space.");
}

void copy_checked(const std::string &from, const std::string &to, const std::atomic<bool> &cancel, bool compare) {
    const auto size = hg::GetFileInfo(from.c_str()).size;
    const auto source = native_name(from), destination = native_name(to);
    if (cancel) throw std::runtime_error("Canceled.");
#ifdef __APPLE__
    const bool cloned = clonefile(source.c_str(), destination.c_str(), 0) == 0;
#else
    const bool cloned = false;
#endif
    std::vector<char> buffer(1024 * 1024);
    auto transfer = [&](bool verify) {
        std::ifstream in(source.c_str(), std::ios::binary);
        std::fstream out(destination.c_str(), std::ios::binary | (verify ? std::ios::in : std::ios::out | std::ios::trunc));
        std::vector<char> other(verify ? buffer.size() : 0);
        if (!in || !out) throw std::runtime_error("Cannot copy " + from + " to " + to);
        size_t remaining = size;
        while (remaining) {
            if (cancel) throw std::runtime_error("Canceled.");
            const size_t n = std::min(remaining, buffer.size());
            if (!in.read(buffer.data(), n)) throw std::runtime_error("Cannot read " + from);
            if (verify) {
                if (!out.read(other.data(), n) || !std::equal(buffer.begin(), buffer.begin() + n, other.begin()))
                    throw std::runtime_error("Copy verification failed.");
            } else if (!out.write(buffer.data(), n)) throw std::runtime_error("Copy failed. Check free disk space.");
            remaining -= n;
        }
        out.close();
        if (!out || hg::GetFileInfo(to.c_str()).size != size) throw std::runtime_error("Incomplete copy of " + from);
    };
    if (!cloned) transfer(false);
    if (compare) transfer(true);
}

// OpenSplat writes a single packed little-endian float element. Validate its exact layout
// and length even when a complete file is too large to hand to the SDK.
uint64_t convert_training_ply(const std::string &path, const std::string &destination, int degree,
    uint64_t &bytes, const std::atomic<bool> &cancel) {
#ifdef _WIN32
    const auto flags = GetFileAttributesW(native_name(path).c_str());
    const bool regular = flags != INVALID_FILE_ATTRIBUTES && !(flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
#else
    struct stat status{};
    const bool regular = lstat(path.c_str(), &status) == 0 && S_ISREG(status.st_mode);
#endif
    bytes = regular ? hg::GetFileInfo(path.c_str()).size : 0;
    if (!bytes) throw std::runtime_error("OpenSplat produced no regular, nonempty result.ply.");
    std::ifstream in(native_name(path).c_str(), std::ios::binary);
    std::string header;
    auto line = [&] {
        std::string text;
        char c;
        while (header.size() < 65536 && in.get(c)) {
            header += c;
            if (c == '\n') {
                if (!text.empty() && text.back() == '\r') text.pop_back();
                return text;
            }
            text += c;
        }
        throw std::runtime_error("Truncated or oversized PLY header.");
    };
    if (line() != "ply" || line() != "format binary_little_endian 1.0")
        throw std::runtime_error("Expected a binary little-endian PLY.");
    auto element = line();
    while (element.compare(0, 8, "comment ") == 0) element = line();
    const std::string prefix = "element vertex ";
    if (element.compare(0, prefix.size(), prefix) || element.find_first_not_of("0123456789", prefix.size()) != std::string::npos)
        throw std::runtime_error("Expected a PLY vertex count.");
    const auto count = std::stoull(element.substr(prefix.size()));
    std::vector<std::string> attributes{"x", "y", "z", "nx", "ny", "nz", "f_dc_0", "f_dc_1", "f_dc_2"};
    for (int i = 0; i < 3 * degree * (degree + 2); ++i) attributes.push_back("f_rest_" + std::to_string(i));
    attributes.insert(attributes.end(), {"opacity", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3"});
    for (const auto &name : attributes)
        if (line() != "property float " + name) throw std::runtime_error("Unexpected PLY layout or SH degree at " + name);
    if (line() != "end_header") throw std::runtime_error("Unexpected PLY properties.");
    const auto stride = attributes.size() * sizeof(float);
    if (!count || header.size() > bytes || (bytes - header.size()) % stride || (bytes - header.size()) / stride != count)
        throw std::runtime_error("Empty or incomplete PLY payload. Check free disk space.");

    // OpenSplat preserves project axes. Convert each row exactly once, without
    // re-encoding raw opacities, scales or quaternions through the preview.
    std::ofstream out(native_name(destination).c_str(), std::ios::binary);
    if (!out.write(header.data(), header.size())) throw std::runtime_error("Cannot write the PLY header.");
    constexpr size_t batch = 4096;
    std::vector<float> rows(batch * attributes.size());
    for (uint64_t first = 0; first < count; first += batch) {
        if (cancel) throw std::runtime_error("Canceled.");
        const auto n = std::min<uint64_t>(batch, count - first);
        if (!in.read(reinterpret_cast<char *>(rows.data()), n * stride))
            throw std::runtime_error("Cannot read the OpenSplat result.");
        for (size_t i = 0; i < n; ++i)
            if (!hg::ConvertGaussianSplatToPLYFrame(rows.data() + i * attributes.size(), attributes.size()))
                throw std::runtime_error("Unsupported OpenSplat PLY layout.");
        if (!out.write(reinterpret_cast<const char *>(rows.data()), n * stride))
            throw std::runtime_error("Cannot write the Gaussian PLY. Check free disk space.");
    }
    out.close();
    if (!out || hg::GetFileInfo(destination.c_str()).size != bytes)
        throw std::runtime_error("Incomplete Gaussian PLY.");
    return count;
}

} // namespace viewer
