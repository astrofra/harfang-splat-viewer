#pragma once

#include <string>
#ifdef _WIN32
#include <foundation/string.h>
#endif

namespace viewer {
#ifdef _WIN32
inline std::wstring native_name(const std::string &path) { return hg::utf8_to_wchar(path); }
#else
inline std::string native_name(const std::string &path) { return path; }
#endif
std::string resolved_path(const std::string &path);
bool within_tree(const std::string &root, const std::string &path);
} // namespace viewer
