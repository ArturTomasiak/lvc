#include <core.hpp>

std::vector<std::filesystem::path> version::checkout(Paths& paths, char** error_message) {
    const std::string              branch_name    = io::content(paths.current, 0, 0, error_message);
    const std::filesystem::path    branch         = paths.branch / branch_name;
    const std::vector<std::string> branch_content = io::content_lines(branch, 1, 1, error_message);
    const std::string              version        = branch_content.empty() ? "" : branch_content[0];

    const std::vector<std::string>           version_content = io::content_lines(paths.object / version, 1, 0, error_message);
    const std::string                        tree_id         = version_content.empty() ? std::string{} : version_content[VERSION_ROOT_TREE];
    TreeMap                                  tree_map        = version::tree_content_map(paths.object, tree_id, error_message);
    std::vector<std::filesystem::path>       working_dir     = paths.resolve({"*"}, version, tree_id, tree_map, 0, 1, 1);
    const std::vector<std::filesystem::path> ignore =
        paths.resolve(io::content_lines(paths.ignore, 0, 0, error_message), version, tree_id, tree_map, 0, 1, 0);

    std::unordered_set<std::filesystem::path> ignore_entries;
    ignore_entries.reserve(ignore.size());
    for (const std::filesystem::path& entry : ignore)
        ignore_entries.insert(std::move(entry));

    std::erase_if(working_dir, [&ignore_entries](const std::filesystem::path& path) { return ignore_entries.contains(path); });

    return working_dir;
}