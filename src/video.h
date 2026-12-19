#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace viewer {

// Blocking writes provide backpressure in offline rendering. Never used by the interactive render loop.
class Video {
public:
    Video(const std::string &output, int width, int height, int fps);
    ~Video();
    Video(const Video &) = delete;
    Video &operator=(const Video &) = delete;
    void write_frame(const uint8_t *rgba, size_t size);
    void finish();

private:
#ifdef _WIN32
    void *input = nullptr, *process = nullptr;
#else
    int input = -1, process = -1;
#endif
    std::string file;
    bool close_pipe();
};

} // namespace viewer
