#include <helper.hpp>

void io::file(const std::filesystem::path& path, std::ios_base::openmode flags, char** error_message) {
    std::ofstream file(path, std::ios::out | flags);
    if (!file) {
        error_message_creator("Could not create file " + path.string(), error_message);
        return;
    }
    file.close();
}

void io::file(
    const std::filesystem::path& path, std::ios_base::openmode flags, const char* content, size_t length, bool compress,
    char** error_message) {
    std::ofstream file(path, std::ios::out | flags);
    if (!file) {
        error_message_creator("Could not create file " + path.string(), error_message);
        return;
    }

    if (compress) {
        if (!deflate(file, const_cast<char*>(content), length)) {
            error_message_creator("Failed to write compressed file " + path.string(), error_message);
            return;
        }
    } else
        file.write(content, length);

    if (!file) {
        error_message_creator("Could not write file " + path.string(), error_message);
        return;
    }

    file.close();
}

std::string io::content(const std::filesystem::path& path, bool decompress, bool ignore_pattern, char** error_message) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return std::string();

    std::string result;
    if (decompress) {
        if (!inflate(file, result)) {
            error_message_creator("Could not decompress file " + path.string(), error_message);
            return {};
        }
        if (ignore_pattern) {
            const size_t newline = result.find('\n');
            if (newline == std::string::npos) {
                error_message_creator("Decompressed file has no header: " + path.string(), error_message);
                return {};
            }
            result.erase(0, newline + 1);
        }
    } else {
        const ptrdiff_t available = file.rdbuf()->in_avail();
        if (available > 0) {
            result.resize(static_cast<size_t>(available));
            file.read(result.data(), available);
            result.resize(static_cast<size_t>(file.gcount()));
        }
        char chunk[16384];
        while (file && file.peek() != std::char_traits<char>::eof()) {
            file.read(chunk, sizeof(chunk));
            result.append(chunk, static_cast<size_t>(file.gcount()));
        }
        if (file.bad())
            return {};
    }
    return result;
}

std::vector<std::string> io::stream_to_lines(std::istream& stream) {
    std::vector<std::string> result;
    result.reserve(PREALLOCATE_SMALL);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        result.push_back(line);
    }
    return result;
}

std::vector<std::string> io::content_lines(const std::filesystem::path& path, bool decompress, bool ignore_pattern, char** error_message) {
    if (!std::filesystem::exists(path))
        return {};
    if (decompress) {
        const std::string decompressed = io::content(path, decompress, ignore_pattern, error_message);
        if (decompressed.empty())
            return {};

        std::istringstream stream(std::move(decompressed));
        return stream_to_lines(stream);
    } else {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
            return {};

        return stream_to_lines(file);
    }
}