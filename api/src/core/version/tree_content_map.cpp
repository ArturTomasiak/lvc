#include "core.hpp"

TreeMap version::tree_content_map(const std::filesystem::path& object, const std::string& root_tree, char** error_message) {
    TreeMap               out;
    std::filesystem::path src = object / (root_tree + postfix_tree_cache);
    if (!std::filesystem::exists(src))
        return out;
    out.reserve(PREALLOCATE);

    std::ifstream stream(src, std::ios::binary);
    while (stream.peek() != std::ifstream::traits_type::eof()) {
        std::string              line;
        std::string              id;
        std::vector<std::string> content;

        std::getline(stream, line);
        id = line;

        while (std::getline(stream, line) && line != TREE_CACHE_SEPARATOR)
            content.push_back(line);

        out.insert({std::move(id), std::move(content)});
    }
    return out;
}