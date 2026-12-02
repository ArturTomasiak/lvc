#include "core.hpp"

void tree_content_map_recursive(const std::filesystem::path& object, const std::string& tree_id, TreeMap& out, char** error_message) {
    const auto                     it      = out.emplace(tree_id, io::content_lines(object / tree_id, 1, 0, error_message)).first;
    const std::vector<std::string> content = it->second;
    for (size_t i = 1; i < content.size(); i++) {
        const std::string& line   = content[i];
        const size_t       first  = line.find(' ');
        const size_t       second = line.find(' ', first + 1);

        std::string_view type(line.data(), first);

        if (type == TYPE_TREE) {
            std::string id = line.substr(first + 1, second - first - 1);
            tree_content_map_recursive(object, id, out, error_message);
        }
    }
}

TreeMap version::tree_content_map(const std::filesystem::path& object, const std::string& root_tree, char** error_message) {
    TreeMap out;
    out.reserve(PREALLOCATE);
    tree_content_map_recursive(object, root_tree, out, error_message);
    return out;
}