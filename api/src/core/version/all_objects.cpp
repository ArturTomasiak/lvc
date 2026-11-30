#include <core.hpp>

static void get_all_paths(
    const std::filesystem::path& object_folder, std::vector<object::info>& out, const std::string tree_id,
    const std::filesystem::path current, const std::unordered_set<std::string_view>& ignore, char** error_message) {
    std::vector<std::string> content = io::content_lines(object_folder / tree_id, 1, 0, error_message);
    for (size_t i = 1; i < content.size(); i++) {
        object::info       object;
        const std::string& line = content[i];

        const size_t first  = line.find(' ');
        const size_t second = line.find(' ', first + 1);

        std::string_view  type(line.data(), first);
        const std::string name = line.substr(second + 1);

        object.type = type == TYPE_TREE ? object::type::tree : object::type::blob;
        object.id.assign(line, first + 1, second - first - 1);
        object.path = current / name;

        if (valid_name(name) == false)
            error_message_creator("Invalid " + std::string(type) + " name: " + name + "\nSuspected tampering within .lvc", error_message);

        if (!ignore.contains(object.path.string()))
            out.push_back(object);
        if (object.type == object::type::tree)
            get_all_paths(object_folder, out, object.id, object.path, ignore, error_message);
    }
}

std::vector<object::info> version::all_objects(
    const std::filesystem::path& object, const std::string& id, const std::unordered_set<std::string_view>& ignore, char** error_message) {
    if (id.empty())
        return {};
    std::vector<std::string> version_content = io::content_lines(object / id, 1, 0, error_message);
    if (version_content.empty())
        return {};
    std::vector<object::info> out;
    out.reserve(PREALLOCATE);
    get_all_paths(object, out, version_content[VERSION_ROOT_TREE], "", ignore, error_message);
    return out;
}

static void map_get_all_paths(
    const std::filesystem::path& object_folder, std::unordered_map<std::filesystem::path, object::info>& out, const std::string tree_id,
    const std::filesystem::path& current, char** error_message) {
    std::vector<std::string> content = io::content_lines(object_folder / tree_id, 1, 0, error_message);
    for (size_t i = 1; i < content.size(); i++) {
        object::info object;

        const std::string& line   = content[i];
        const size_t       first  = line.find(' ');
        const size_t       second = line.find(' ', first + 1);

        std::string_view  type(line.data(), first);
        const std::string name = line.substr(second + 1);

        object.type = type == TYPE_TREE ? object::type::tree : object::type::blob;
        object.id.assign(line, first + 1, second - first - 1);
        object.path = current / name;

        if (valid_name(name) == false)
            error_message_creator("Invalid " + std::string(type) + " name: " + name + "\nSuspected tampering within .lvc", error_message);

        const auto it = out.emplace(object.path, std::move(object)).first;

        if (it->second.type == object::type::tree) {
            map_get_all_paths(object_folder, out, it->second.id, it->second.path, error_message);
        }
    }
}

std::unordered_map<std::filesystem::path, object::info>
version::map_all_objects(Paths& paths, const std::string& id, char** error_message) {
    if (id.empty())
        return {};
    std::vector<std::string> version_content = io::content_lines(paths.object / id, 1, 0, error_message);
    if (version_content.empty())
        return {};
    std::unordered_map<std::filesystem::path, object::info> out;
    out.reserve(PREALLOCATE);
    map_get_all_paths(paths.object, out, version_content[VERSION_ROOT_TREE], "", error_message);
    return out;
}