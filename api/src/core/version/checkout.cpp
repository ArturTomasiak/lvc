#include <core.hpp>

std::vector<std::filesystem::path> version::checkout(Paths& paths, char** error_message) {
    const std::string           branch_name    = io::content(paths.current, 0, error_message);
    const std::filesystem::path branch         = paths.branch / branch_name;
    const Lines                 branch_content = io::content_lines(branch, 1, error_message);
    std::string                 version;
    Lines                       version_content;
    std::string                 tree_id;
    TreeMap                     tree_map;
    VersionMap                  version_map;

    if (!branch_content.empty()) {
        version         = branch_content.empty() ? "" : branch_content[0];
        version_content = io::content_lines(paths.object / version, 1, error_message);
        tree_id         = version_content.empty() ? std::string{} : version_content[VERSION_ROOT_TREE];
        tree_map        = version::tree_content_map(paths.object, tree_id, error_message);
        version_map     = version::map_all_objects(tree_id, tree_map, error_message);
    }

    std::vector<std::filesystem::path>       working_dir = paths.resolve({"*"}, version, tree_id, tree_map, 0, 1, 1);
    const std::vector<std::filesystem::path> ignore =
        paths.resolve(io::content_lines(paths.ignore, 0, error_message), version, tree_id, tree_map, 0, 1, 0);

    std::unordered_set<std::filesystem::path> ignore_entries;
    ignore_entries.reserve(ignore.size());
    for (const std::filesystem::path& entry : ignore)
        ignore_entries.insert(std::move(entry));

    std::erase_if(working_dir, [&](const std::filesystem::path& relative) {
        const std::filesystem::path        path   = paths.root / relative;
        const std::filesystem::file_status status = std::filesystem::status(path);

        if (ignore_entries.contains(relative))
            return true;

        const auto it = version_map.find(relative);

        if (it == version_map.end())
            return false;

        switch (status.type()) {
            case std::filesystem::file_type::not_found:
                return false;
            case std::filesystem::file_type::directory:
                return it->second.type == object::type::tree;
            default: {
                if (it->second.type != object::type::blob)
                    return false;

                const std::string buffer = io::content(path, 0, error_message);
                char              id[65];
                sha256(buffer.data(), buffer.size(), id);
                return it->second.id == id;
            }
        }
    });

    return working_dir;
}