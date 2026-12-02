#include "core.hpp"

static void validate_local(std::filesystem::path& path, char** error_message) {
    if (!std::filesystem::is_directory(path / ".lvc"))
        error_message_creator("Clone has no .lvc folder", error_message);
}

static void clone_local(Paths& paths, std::filesystem::path path, bool clone_versioning, char** error_message) {
    Paths                          their_paths(path.c_str(), false, error_message);
    const std::string              default_branch_name = io::content(their_paths.lvc / filename_default, 0, 0, error_message);
    const std::vector<std::string> default_branch      = io::content_lines(their_paths.branch / default_branch_name, 1, 1, error_message);
    const std::string              version             = default_branch.empty() ? std::string{} : default_branch[0];

    if (!std::filesystem::is_directory(their_paths.lvc)) {
        error_message_creator("Clone has no .lvc folder", error_message);
        return;
    }

    if (clone_versioning) {
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.lvc});
        try {
            std::filesystem::recursive_directory_iterator iterator(their_paths.lvc);
            for (const std::filesystem::directory_entry& entry : iterator) {
                const std::filesystem::path dest = paths.root / entry.path().lexically_relative(their_paths.root);
                if (entry.is_directory()) {
                    if (entry.path().filename() == foldername_tmp) {
                        iterator.disable_recursion_pending();
                        continue;
                    }
                    paths.move_pending({.type = PendingType::create_directory, .dest = dest});
                    continue;
                }
                const Pending   pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = dest};
                std::error_code ec;
                std::filesystem::copy(entry.path(), pending.src, std::filesystem::copy_options::overwrite_existing, ec);
                paths.move_pending(pending);
                if (ec) {
                    error_message_creator("Failed to copy the lvc folder", error_message);
                    return;
                }
            }
        } catch (const std::filesystem::filesystem_error& error) {
            error_message_creator(error.what(), error_message);
            return;
        }

        const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.current};
        io::file(
            pending.src, std::ios::binary | std::ios::trunc, default_branch_name.c_str(), default_branch_name.size(), 0, error_message);
        paths.move_pending(pending);
    }

    if (!version.empty()) {
        const std::vector<std::string>  version_content = io::content_lines(their_paths.object / version, 1, 0, error_message);
        const std::string               tree_id         = version_content.empty() ? std::string{} : version_content[VERSION_ROOT_TREE];
        TreeMap                         tree_map        = version::tree_content_map(their_paths.object, tree_id, error_message);
        const std::vector<object::info> objects         = version::all_objects(their_paths.object, tree_id, tree_map, {}, error_message);
        for (const object::info& object : objects) {
            const std::filesystem::path path = paths.root / object.path;
            if (object.type == object::type::blob) {
                const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = path};
                std::string   buffer  = io::content(their_paths.object / object.id, 1, 1, error_message);
                io::file(pending.src, std::ios::binary | std::ios::trunc, buffer.data(), buffer.size(), 0, error_message);
                paths.move_pending(pending);
            } else if (object.type == object::type::tree)
                paths.move_pending({.type = PendingType::create_directory, .dest = path});
        }
    }
}

static void clone_remote(Paths& paths, std::string& link, bool clone_versioning, char** error_message) {
    // TODO
}

void repository::clone(Paths& paths, std::string path, bool clone_versioning, char** error_message) {
    if (std::filesystem::is_directory(path))
        clone_local(paths, path, clone_versioning, error_message);
    else
        clone_remote(paths, path, clone_versioning, error_message);
}