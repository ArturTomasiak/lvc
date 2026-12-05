#pragma once
#include <chrono>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <lvc.hpp>
#include <vector>

struct Paths;

#define CHECKALLOC(dest, error_message, ...)                                                                                               \
    do {                                                                                                                                   \
        if ((dest) == nullptr) {                                                                                                           \
            error_message_creator("Memory allocation failed", error_message);                                                              \
            return __VA_ARGS__;                                                                                                            \
        }                                                                                                                                  \
    } while (false)

#define CHECKERROR(error_message, ...)                                                                                                     \
    if (*error_message) [[unlikely]]                                                                                                       \
    return __VA_ARGS__

void sha256(const char* in, uint64_t in_len, char out[65]);
bool deflate(std::ostream& file, char* data, size_t size);
bool inflate(std::istream& file, std::string& output);

void insert_pattern(std::string& dest, const std::string& type, const char* category);

namespace io {
    void file(const std::filesystem::path& path, std::ios_base::openmode flags, char** error_message);
    void file(
        const std::filesystem::path& path, std::ios_base::openmode flags, const char* content, size_t length, bool compress,
        char** error_message);
    std::string              content(const std::filesystem::path& path, bool decompress, bool ignore_pattern, char** error_message);
    std::vector<std::string> content_lines(const std::filesystem::path& path, bool decompress, bool ignore_pattern, char** error_message);
    std::vector<std::string> stream_to_lines(std::istream& stream);
}

inline std::string lvc_stamp(const std::filesystem::file_time_type& time) {
    const auto ns  = std::chrono::floor<std::chrono::nanoseconds>(clock_cast<std::chrono::system_clock>(time));
    const auto sec = floor<std::chrono::seconds>(ns);
    return std::format("{:%d-%m-%y-%H-%M-%S},{:09}", sec, (ns - sec).count());
}

inline bool valid_name(std::string_view name) {
    if (name.empty() || name == "..")
        return false;

    if (name.find_first_of("/\\\0\n") != std::string_view::npos)
        return false;

    return true;
}

inline void error_message_creator(const std::string message, char** dest) {
    if (*dest)
        return;
    *dest = static_cast<char*>(malloc(message.size() + 1));
    memcpy(*dest, message.c_str(), message.size() + 1);
}