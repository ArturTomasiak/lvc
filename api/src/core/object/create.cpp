#include <core.hpp>

void object::create(
    const std::filesystem::path& object, std::string type, std::string& content, std::string& out_id, char** error_message) {
    char content_id[65];
    sha256(content.data(), content.size(), content_id);
    out_id = content_id;

    const std::filesystem::path dest = object / out_id;

    if (std::filesystem::is_regular_file(dest))
        return;

    io::file(dest, std::ios::binary | std::ios::trunc, content.data(), content.size(), 0, error_message);
}