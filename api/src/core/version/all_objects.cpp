#include <core.hpp>

static void get_all_paths(
    const std::filesystem::path& object_folder, std::vector<object::info>& out, const std::string& tree_id, const TreeMap& tree_map,
    const std::filesystem::path& current, const std::unordered_set<std::string_view>& ignore, char** error_message) {
    const auto it = tree_map.find(tree_id);
    if (it == tree_map.end())
        return;

    std::vector<std::string> content = it->second;
    for (size_t i = 1; i < content.size(); i++) {
        object::info       object;
        const std::string& line = content[i];

        const size_t first  = line.find(' ');
        const size_t second = line.find(' ', first + 1);
        const size_t third  = line.find(' ', second + 1);

        std::string_view  type(line.data(), first);
        const std::string name = line.substr(second + 1, third - second - 1);

        object.type = type == TYPE_TREE ? object::type::tree : object::type::blob;
        object.id.assign(line, first + 1, second - first - 1);
        object.path = current / name;
        object.stamp.assign(line, third + 1);

        if (valid_name(name) == false)
            error_message_creator("Invalid " + std::string(type) + " name: " + name + "\nSuspected tampering within .lvc", error_message);

        if (!ignore.contains(object.path.string()))
            out.push_back(object);
        if (object.type == object::type::tree)
            get_all_paths(object_folder, out, object.id, tree_map, object.path, ignore, error_message);
    }
}

std::vector<object::info> version::all_objects(
    const std::filesystem::path& object, const std::string& tree_id, const TreeMap& tree_map,
    const std::unordered_set<std::string_view>& ignore, char** error_message) {
    std::vector<object::info> out;
    if (tree_id.empty())
        return out;
    out.reserve(PREALLOCATE);
    get_all_paths(object, out, tree_id, tree_map, "", ignore, error_message);
    return out;
}

static void map_get_all_paths(
    const std::filesystem::path& object_folder, std::unordered_map<std::filesystem::path, object::info>& out, const std::string& tree_id,
    const std::filesystem::path& current, const TreeMap& tree_map, char** error_message) {
    const auto it = tree_map.find(tree_id);
    if (it == tree_map.end())
        return;

    std::vector<std::string> content = it->second;

    for (size_t i = 1; i < content.size(); i++) {
        object::info object;

        const std::string& line   = content[i];
        const size_t       first  = line.find(' ');
        const size_t       second = line.find(' ', first + 1);
        const size_t       third  = line.find(' ', second + 1);

        std::string_view  type(line.data(), first);
        const std::string name = line.substr(second + 1, third - second - 1);

        object.type = type == TYPE_TREE ? object::type::tree : object::type::blob;
        object.id.assign(line, first + 1, second - first - 1);
        object.path = current / name;
        object.stamp.assign(line, third + 1);

        if (valid_name(name) == false)
            error_message_creator("Invalid " + std::string(type) + " name: " + name + "\nSuspected tampering within .lvc", error_message);

        const auto it = out.emplace(object.path, std::move(object)).first;

        if (it->second.type == object::type::tree) {
            map_get_all_paths(object_folder, out, it->second.id, it->second.path, tree_map, error_message);
        }
    }
}

std::unordered_map<std::filesystem::path, object::info>
version::map_all_objects(Paths& paths, const std::string& root_tree, const TreeMap& tree_map, char** error_message) {
    std::unordered_map<std::filesystem::path, object::info> out;
    if (root_tree.empty())
        return out;
    out.reserve(PREALLOCATE);
    map_get_all_paths(paths.object, out, root_tree, "", tree_map, error_message);
    return out;
}