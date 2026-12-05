#include <core.hpp>

static void insert_id(
    const std::filesystem::path& object_folder, std::unordered_set<std::string>& out, const std::string tree_id,
    const std::filesystem::path current, std::unordered_set<std::string_view>& ignore, char** error_message) {
    std::vector<std::string> content = io::content_lines(object_folder / tree_id, 1, 0, error_message);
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

        if (object.type == object::type::tree)
            insert_id(object_folder, out, object.id, object.path, ignore, error_message);
        if (!ignore.contains(object.path.string()))
            out.insert(object.id);
    }
}

std::unordered_set<std::string>
version::all_ids(Paths& paths, const std::string& id, std::unordered_set<std::string_view> ignore, char** error_message) {
    if (id.empty())
        return {};
    std::vector<std::string> version_content = io::content_lines(paths.object / id, 1, 0, error_message);
    if (version_content.empty())
        return {};

    std::unordered_set<std::string> out;
    out.reserve(PREALLOCATE);
    insert_id(paths.object, out, version_content[VERSION_ROOT_TREE], "", ignore, error_message);
    return out;
}