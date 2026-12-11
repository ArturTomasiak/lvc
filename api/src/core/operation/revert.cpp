#include <core.hpp>

// Revert specified files or all files if no input is given in the working
// directory to the state of the version_id. Does not touch files specified by
// lvc.ignore.

void operation::revert(Paths& paths, std::string version_id, Lines& input_raw, char** error_message) {
    if (!lvc_version_exists(paths.lvc.c_str(), version_id.c_str(), error_message)) {
        error_message_creator("Invalid version ID " + version_id, error_message);
        return;
    }

    const Lines                        version_content = io::content_lines(paths.object / version_id, 1, error_message);
    const std::string                  tree_id         = version_content.empty() ? std::string{} : version_content[VERSION_ROOT_TREE];
    TreeMap                            tree_map        = version::tree_content_map(paths.object, tree_id, error_message);
    Lines                              ignore_raw      = io::content_lines(paths.ignore, 0, error_message);
    std::vector<std::filesystem::path> ignore          = paths.resolve(ignore_raw, version_id, tree_id, tree_map, 0, 1, 0);
    CHECKERROR(error_message);

    std::unordered_set<std::string_view> ignore_set;
    ignore_set.reserve(ignore.size());
    for (const std::string& entry : ignore)
        ignore_set.insert(entry);

    if (!tree_map.contains(tree_id)) {
        error_message_creator("Cannot revert: missing root tree for version " + version_id, error_message);
        return;
    }

    std::vector<object::info> objects = version::all_objects(tree_id, tree_map, ignore_set, error_message);

    if (input_raw.empty())
        input_raw.push_back("/");

    std::vector<std::filesystem::path> input = paths.resolve(input_raw, version_id, tree_id, tree_map, 0, 1, 0);
    CHECKERROR(error_message);

    std::unordered_set<std::filesystem::path> input_set(input.begin(), input.end());
    for (const std::filesystem::path& entry : ignore)
        input_set.erase(entry);

    std::erase_if(objects, [&input_set](const object::info& entry) { return !input_set.contains(entry.path); });

    std::vector<std::filesystem::path> remove_dir;

    try {
        std::filesystem::recursive_directory_iterator iterator(paths.root);
        for (const std::filesystem::directory_entry& entry : iterator) {
            std::filesystem::path relative = entry.path().lexically_relative(paths.root);
            if (!input_set.contains(relative.string()))
                continue;
            if (std::filesystem::is_directory(entry.path()))
                remove_dir.emplace_back(std::move(entry.path()));
            else
                paths.move_pending({.type = PendingType::remove, .dest = std::move(entry.path())});
        }
    } catch (const std::filesystem::filesystem_error& error) {
        error_message_creator("Directory iteration failure", error_message);
        return;
    }

    for (size_t i = remove_dir.size(); i > 0;)
        paths.move_pending({.type = PendingType::remove_conditional_empty, .dest = std::move(remove_dir[--i])});

    for (object::info& object : objects) {
        if (object.type == object::type::blob) {
            const std::filesystem::path blob = paths.object / object.id;
            if (!std::filesystem::is_regular_file(blob)) {
                error_message_creator("Missing blob: " + object.id, error_message);
                return;
            }
            std::string buffer  = io::content(blob, 1, error_message);
            Pending     pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.root / object.path};
            io::file(pending.src, std::ios::binary | std::ios::trunc, buffer.data(), buffer.size(), 0, error_message);
            paths.move_pending({.type = PendingType::create_directories_conditional, .dest = pending.dest.parent_path()});
            paths.move_pending(pending);
        } else {
            paths.move_pending({.type = PendingType::create_directory_conditional, .dest = paths.root / object.path});
        }
    }

    if (!*error_message)
        std::cout << "Successfully reverted to: " << version_id;
}