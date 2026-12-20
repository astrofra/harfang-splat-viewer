#pragma once

#include <string>

namespace viewer {

std::string application_directory();
std::string temp_root();
bool publish(const std::string &from, const std::string &to);

struct WorkDirectory {
    std::string path;
    explicit WorkDirectory(const std::string &parent = temp_root());
    ~WorkDirectory();
    WorkDirectory(const WorkDirectory &) = delete;
    WorkDirectory &operator=(const WorkDirectory &) = delete;
    std::string file(const std::string &name) const;
};

} // namespace viewer
