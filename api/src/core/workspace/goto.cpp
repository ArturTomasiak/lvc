#include <core.hpp>

void branch::_goto(Paths& paths, std::string dest_name, char** error_message) {
    const std::string     src_name  = io::content(paths.current, 0, error_message);
    std::filesystem::path dest_path = paths.branch / dest_name;
    if (!std::filesystem::is_regular_file(dest_path))
        error_message_creator("branch " + dest_name + " doesn't exist", error_message);
    if (dest_name == src_name)
        error_message_creator("Already in " + dest_name, error_message);
    CHECKERROR(error_message);
    if (src_name == dest_name)
        error_message_creator("Current branch is already " + dest_name, error_message);
    const std::filesystem::path src_operation  = paths.local / src_name;
    const std::filesystem::path dest_operation = paths.local / dest_name;
    const Lines                 dest_versions  = io::content_lines(dest_path, 1, error_message);
    std::string                 dest_id        = dest_versions.empty() ? std::string{} : dest_versions[0];
    const Lines                 src_versions   = io::content_lines(paths.branch / src_name, 1, error_message);
    std::string                 src_id;
    Lines                       src_content;
    std::string                 src_tree_id;
    const std::filesystem::path dest_tmp = dest_operation / filename_tmp;
    Lines                       dest_content;
    std::string                 dest_tree_id;
    bool                        remove_tmp = false;

    if (!src_versions.empty()) {
        src_id      = src_versions.empty() ? "" : src_versions[0];
        src_content = io::content_lines(paths.object / src_id, 1, error_message);
        src_tree_id = src_content.empty() ? std::string{} : src_content[VERSION_ROOT_TREE];
    }

    const TreeMap src_tree_map = version::tree_content_map(paths.object, src_tree_id, error_message);

    std::filesystem::path dest_object_dir;
    if (std::filesystem::is_regular_file(dest_tmp)) {
        dest_object_dir    = dest_operation / foldername_object;
        std::string tmp_id = io::content(dest_tmp, 0, error_message);
        dest_content       = io::content_lines(dest_object_dir / tmp_id, 1, error_message);
        dest_tree_id       = dest_content.empty() ? std::string{} : dest_content[VERSION_ROOT_TREE];
        remove_tmp         = true;
    } else {
        dest_object_dir = paths.object;
        if (!dest_id.empty()) {
            dest_content = io::content_lines(paths.object / dest_id, 1, error_message);
            dest_tree_id = dest_content[VERSION_ROOT_TREE];
        }
    }

    TreeMap                         dest_tree_map = version::tree_content_map(dest_object_dir, dest_tree_id, error_message);
    std::vector<object::info>       dest_objects  = version::all_objects(dest_tree_id, dest_tree_map, {}, error_message);
    const std::vector<object::info> src_objects   = version::all_objects(src_tree_id, src_tree_map, {}, error_message);

    const Lines                               src_ignore_raw = io::content_lines(paths.ignore, 0, error_message);
    const std::vector<std::filesystem::path>  src_ignore     = paths.resolve(src_ignore_raw, dest_id, dest_tree_id, dest_tree_map, 0, 1, 0);
    std::unordered_set<std::filesystem::path> src_ignore_set(src_ignore.begin(), src_ignore.end());
    if (src_id.empty() || branch::changed_since_ver(paths, src_objects, src_ignore_set, error_message))
        version::create_tmp(paths, src_operation, src_ignore_set, error_message);
    {
        std::vector<std::filesystem::path> remove_dir;
        remove_dir.reserve(PREALLOCATE);

        try {
            std::filesystem::recursive_directory_iterator iterator(paths.root);
            for (const std::filesystem::directory_entry& entry : iterator) {
                if (entry.is_directory() && entry.path().filename() == ".lvc") {
                    iterator.disable_recursion_pending();
                    continue;
                }
                std::filesystem::path relative = entry.path().lexically_relative(paths.root);
                if (src_ignore_set.contains(relative.generic_string())) {
                    if (entry.is_directory())
                        iterator.disable_recursion_pending();
                    continue;
                }
                if (std::filesystem::is_directory(entry.path()))
                    remove_dir.push_back(std::move(entry.path()));
                else
                    paths.move_pending({.type = PendingType::remove, .dest = std::move(entry.path())});
            }
        } catch (const std::filesystem::filesystem_error& error) {
            error_message_creator("Directory iteration failure", error_message);
            return;
        }

        for (size_t i = remove_dir.size(); i > 0;)
            paths.move_pending({.type = PendingType::remove_conditional_empty, .dest = remove_dir[--i]});
    }

    for (const object::info& object : dest_objects) {
        if (!src_ignore_set.contains(object.path))
            continue;

        const std::filesystem::path path = paths.root / object.path;

        if (!std::filesystem::exists(path))
            continue;

        if (object.type == object::type::tree && std::filesystem::is_directory(path))
            continue;

        error_message_creator("Switching branches would overwrite an ignored path: " + object.path.string(), error_message);
    }

    CHECKERROR(error_message);
    for (object::info& object : dest_objects) {
        const std::filesystem::path path = paths.root / object.path;

        paths.move_pending({.type = PendingType::create_directories_conditional, .dest = path.parent_path()});
        if (object.type == object::type::blob) {
            const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = path};
            std::string   buffer  = io::content(dest_object_dir / object.id, 1, error_message);
            io::file(pending.src, std::ios::binary | std::ios::trunc, buffer.data(), buffer.size(), 0, error_message);
            paths.move_pending(pending);
        } else if (object.type == object::type::tree)
            paths.move_pending({.type = PendingType::create_directory_conditional, .dest = path});
    }

    const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.current};
    io::file(pending.src, std::ios::binary | std::ios::trunc, dest_name.c_str(), dest_name.size(), 0, error_message);
    paths.move_pending(pending);

    if (remove_tmp) {
        paths.move_pending({.type = PendingType::remove, .dest = dest_tmp});
        paths.move_pending({.type = PendingType::remove_all, .dest = dest_object_dir});
    }
    CHECKERROR(error_message);
}