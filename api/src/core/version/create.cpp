#include <core.hpp>
#include <sys/stat.h>

// TREE PATTERN
// <type> <id> <name>

using ObjectMap = std::unordered_map<std::filesystem::path, std::string>;

struct VersionObject {
    std::string type;
    std::string id;
    std::string name;
};

struct Tree {
    std::filesystem::path                             relative;
    std::vector<VersionObject>                        objects;
    std::unordered_map<std::filesystem::path, size_t> objects_map;
};

struct TreeRelation {
    std::string               name;
    Tree                      tree;
    std::vector<TreeRelation> children;
};

static TreeRelation tree_relation_create(const std::string& name, const std::filesystem::path& relative) {
    TreeRelation tree_relation{.name = name, .tree = {.relative = relative}};
    tree_relation.children.reserve(PREALLOCATE_SMALL);
    tree_relation.tree.objects.reserve(PREALLOCATE_SMALL);
    tree_relation.tree.objects_map.reserve(PREALLOCATE_SMALL);
    return tree_relation;
}

static void add_object(
    const std::filesystem::path& path, const std::filesystem::path& relative, const std::filesystem::path& object_dir, Tree& tree,
    std::ofstream& stat_cache, char** error_message) {
    struct stat s{};
    if (stat((path).c_str(), &s) != 0) {
        error_message_creator("Failed to get file metadata: " + relative.string(), error_message);
        return;
    }

    std::string    filename = path.filename();
    VersionObject* object;
    const auto     it = tree.objects_map.find(filename);
    if (it != tree.objects_map.end())
        object = &tree.objects[it->second];
    else {
        tree.objects_map.insert({filename, tree.objects.size()});
        object = &tree.objects.emplace_back();
    }
    object->name       = filename;
    object->type       = TYPE_BLOB;
    std::string buffer = io::content(path, 0, error_message);
    object::create(object_dir, TYPE_BLOB, buffer, object->id, error_message);

    stat_cache << s.st_mtim.tv_sec << ' ';
    stat_cache << s.st_mtim.tv_nsec << ' ';
    stat_cache << s.st_ctim.tv_sec << ' ';
    stat_cache << s.st_ctim.tv_nsec << ' ';
    stat_cache << s.st_ino << ' ';
    stat_cache << s.st_dev << ' ';
    stat_cache << s.st_size << ' ';
    stat_cache << relative.string() << '\n';
}

static void rem_object(const std::filesystem::path& filename, Tree& tree) {
    const auto it = tree.objects_map.find(filename);
    if (it != tree.objects_map.end()) {
        size_t i = it->second;
        tree.objects_map.erase(it);
        tree.objects.erase(tree.objects.begin() + i);
        for (auto& [name, index] : tree.objects_map)
            if (index > i)
                index--;
    }
}

static std::string tree_builder(
    const std::filesystem::path& root, TreeRelation& relation, const std::filesystem::path& object_dir, std::string& tree_cache,
    char** error_message) {
    std::string tree_content;

    for (TreeRelation& child : relation.children) {
        tree_content += TYPE_TREE;
        tree_content += " ";
        tree_content += tree_builder(root, child, object_dir, tree_cache, error_message);
        tree_content += " ";
        tree_content += child.tree.relative.filename();
        tree_content += "\n";
    }

    for (VersionObject& object : relation.tree.objects) {
        tree_content += TYPE_BLOB;
        tree_content += " ";
        tree_content += object.id;
        tree_content += " ";
        tree_content += object.name;
        tree_content += "\n";
    }

    std::string id;
    object::create(object_dir, TYPE_TREE, tree_content, id, error_message);
    tree_cache += id + '\n' + tree_content + std::string{TREE_CACHE_SEPARATOR} + '\n';
    return id;
}

static void tree_from_version(
    const std::filesystem::path& object_dir, TreeRelation& tree_relation, const std::string& tree_id, const std::filesystem::path& current,
    const TreeMap& tree_map, char** error_message) {
    const auto it = tree_map.find(tree_id);
    if (it == tree_map.end()) {
        error_message_creator("Missing tree: " + tree_id, error_message);
        return;
    }
    const Lines& tree_content   = it->second;
    tree_relation.tree.relative = current;
    for (size_t i = 0; i < tree_content.size(); ++i) {
        std::string   line = tree_content[i];
        VersionObject object;

        const size_t first  = line.find(' ');
        const size_t second = line.find(' ', first + 1);

        object.type.assign(line, 0, first);
        object.id.assign(line, first + 1, second - first - 1);
        object.name.assign(line, second + 1);

        if (object.type == TYPE_TREE) { // tree objects are inserted in tree_builder
            tree_from_version(
                object_dir, tree_relation.children.emplace_back(tree_relation_create(object.name, current)), object.id,
                current / object.name, tree_map, error_message);
        } else {
            tree_relation.tree.objects_map.insert({object.name, tree_relation.tree.objects.size()});
            tree_relation.tree.objects.push_back(std::move(object));
        }
    }
}

static TreeRelation& ensure_tree(TreeRelation& root, const std::filesystem::path& relative, std::filesystem::path::iterator it) {
    TreeRelation* parent = &root;
    for (; it != relative.end(); it++) {
        const std::string          name     = it->string();
        std::vector<TreeRelation>& children = parent->children;

        auto child = std::find_if(children.begin(), children.end(), [&](const TreeRelation& entry) { return entry.name == name; });

        if (child == children.end()) {
            rem_object(name, parent->tree);
            parent = &children.emplace_back(tree_relation_create(name, parent->tree.relative / *it));
        } else {
            parent = &*child;
        }
    }
    return *parent;
}

static void
remove_subtree(TreeRelation& tree_relation, const std::filesystem::path& relative, std::filesystem::path::iterator relative_it) {
    const std::filesystem::path parent = relative.parent_path();
    const std::filesystem::path name   = relative.filename();

    if (tree_relation.tree.relative == parent) {
        rem_object(name, tree_relation.tree);
    }

    for (auto it = tree_relation.children.begin(); it != tree_relation.children.end(); it++) {
        if (it->tree.relative == relative) {
            tree_relation.children.erase(it);
            return;
        } else if (it->name == relative_it->string()) {
            remove_subtree(*it, relative, std::next(relative_it));
            return;
        }
    }
}

static std::string build(
    Paths& paths, const std::filesystem::path& object_dir, const std::string& tree_id, const std::vector<std::filesystem::path>& status,
    const TreeMap& tree_map, std::ofstream& stat_cache, char** error_message) {
    TreeRelation tree_relation = tree_relation_create({}, {});

    if (!tree_id.empty())
        tree_from_version(object_dir, tree_relation, tree_id, {}, tree_map, error_message);

    for (const std::filesystem::path& relative : status) {
        const std::filesystem::path path = paths.root / relative;

        const std::filesystem::file_status file_status = std::filesystem::status(path);
        if (file_status.type() == std::filesystem::file_type::directory) {
            ensure_tree(tree_relation, relative, relative.begin());
        } else if (file_status.type() == std::filesystem::file_type::regular) {
            const std::filesystem::path parent_path = relative.parent_path();
            TreeRelation&               parent      = ensure_tree(tree_relation, parent_path, parent_path.begin());
            if (!tree_id.empty()) {
                const std::string name = relative.filename().string();
                std::erase_if(parent.children, [&](const TreeRelation& child) { return child.name == name; });
            }
            add_object(path, relative, object_dir, parent.tree, stat_cache, error_message);
        } else if (file_status.type() == std::filesystem::file_type::not_found) {
            remove_subtree(tree_relation, relative, relative.begin());
        }
    }

    std::string tree_cache;
    std::string out     = tree_builder(paths.root, tree_relation, object_dir, tree_cache, error_message);
    Pending     pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = object_dir / (out + postfix_tree_cache)};
    io::file(pending.src, std::ios::binary | std::ios::trunc, tree_cache.data(), tree_cache.size(), 0, error_message);
    paths.move_pending(pending);
    return out;
}

static std::vector<std::filesystem::path> process_input(
    Paths& paths, const Lines& input_raw, const std::string& version_id, const std::string& tree_id, const TreeMap& tree_map,
    char** error_message) {
    std::vector<std::filesystem::path> input = paths.resolve(input_raw, version_id, tree_id, tree_map, 0, 1, 1);

    if (std::filesystem::exists(paths.ignore)) {
        const std::vector<std::filesystem::path> ignore =
            paths.resolve(io::content_lines(paths.ignore, 0, error_message), version_id, tree_id, tree_map, 0, 1, 0);

        const std::unordered_set<std::filesystem::path> ignore_entries(ignore.begin(), ignore.end());
        std::erase_if(input, [&ignore_entries](const std::filesystem::path& entry) { return ignore_entries.contains(entry); });
    }

    return input;
}

static bool confirm_input(
    Paths& paths, const std::vector<std::filesystem::path>& input, const std::string& tree_id, const TreeMap& tree_map,
    const std::string& branch_name, bool merge, char** error_message) {
    VersionMap version_map = version::map_all_objects(tree_id, tree_map, error_message);
    std::cout << "Snapshot contents:\n";
    for (const std::filesystem::path& path : input) {
        const auto status = std::filesystem::status(paths.root / path);
        const auto it     = version_map.find(path);
        if (status.type() == std::filesystem::file_type::regular)
            std::cout << path << '\n';
        else if (status.type() == std::filesystem::file_type::not_found && it != version_map.end() && it->second.type == object::type::blob)
            std::cout << "DELETED " << path << '\n';
    }
    while (true) {
        std::string answer;
        if (merge)
            std::cout << "Merge detected. Input was ignored and all files are versioned.";
        std::cout << "{" << branch_name << "} Confirm snapshot (Y/N): ";
        std::getline(std::cin, answer);
        const char charanswer = std::tolower(answer[0]);
        if (charanswer == 'y')
            return true;
        else if (charanswer == 'n')
            return false;
        std::cout << "Invalid answer.\n";
    }
}

static void stat_cache_previous_ver(
    Paths& paths, std::ofstream& stat_cache, const std::string& version_id, const std::vector<std::filesystem::path>& input,
    char** error_message) {
    if (version_id.empty())
        return;
    std::unordered_set<std::filesystem::path> input_set(input.begin(), input.end());
    const Lines                               cache = io::content_lines(paths.cache / version_id, 0, error_message);
    for (const std::string& line : cache) {
        size_t path_start = 0;
        for (int i = 0; i < 7; i++) {
            path_start = line.find(' ', path_start) + 1;
        }
        const std::filesystem::path path = line.substr(path_start);
        if (!input_set.contains(path) && std::filesystem::exists(paths.root / path))
            stat_cache << line << '\n';
    }
}

void version::create(Paths& paths, const Lines& input_raw, std::string message, std::string author, char** error_message) {
    const std::string                  branch_name    = io::content(paths.current, 0, error_message);
    const std::filesystem::path        branch         = paths.branch / branch_name;
    const Lines                        branch_content = io::content_lines(branch, 1, error_message);
    const std::filesystem::path        local          = paths.local / branch_name;
    const std::filesystem::path        merge          = local / filename_merge;
    const std::filesystem::path        conflict       = local / filename_conflict;
    std::vector<std::filesystem::path> input;
    std::string                        merge_buffer;
    std::string                        version_id;
    std::string                        tree_id;
    if (!branch_content.empty()) {
        version_id                  = branch_content[0];
        const Lines version_content = io::content_lines(paths.object / version_id, 1, error_message);
        if (version_content[VERSION_ROOT_TREE].empty()) {
            error_message_creator("Failed to read latest version, ID: " + version_id, error_message);
            return;
        }
        tree_id = version_content[VERSION_ROOT_TREE];
    }

    const TreeMap tree_map = version::tree_content_map(paths.object, tree_id, error_message);
    if (std::filesystem::is_regular_file(merge)) {
        merge_buffer = io::content(merge, 0, error_message);
        input        = process_input(paths, {"*"}, version_id, tree_id, tree_map, error_message);
#ifndef LVC_BENCHMARK_BUILD
        if (!confirm_input(paths, input, tree_id, tree_map, branch_name, 1, error_message))
            return;
#endif
    } else {
        input = process_input(paths, input_raw, version_id, tree_id, tree_map, error_message);
#ifndef LVC_BENCHMARK_BUILD
        if (!confirm_input(paths, input, tree_id, tree_map, branch_name, error_message))
            return;
#endif
    }

    Pending       stat_cache_pending = {.type = PendingType::rename, .src = paths.get_tmp_file()};
    std::ofstream stat_cache(stat_cache_pending.src, std::ios::binary | std::ios::trunc | std::ios::out);
    stat_cache_previous_ver(paths, stat_cache, version_id, input, error_message);

    if (!operation::conflicts_handled(paths.root, conflict, error_message)) {
        error_message_creator("Unhandled conflicts. Use lvc conflict for the list of conflicts.", error_message);
        return;
    }

    std::string buffer = build(paths, paths.object, tree_id, input, tree_map, stat_cache, error_message);
    buffer += "\n" + message + "\n" + author;
    if (!merge_buffer.empty()) {
        buffer += "\n" + merge_buffer;
    }
    const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = branch};

    std::string new_version;
    object::create(paths.object, TYPE_VERSION, buffer, new_version, error_message);

    stat_cache_pending.dest = paths.cache / new_version;
    paths.move_pending(stat_cache_pending);

    std::string new_branch;
    new_branch.reserve(65 * (branch_content.size() + 3));
    new_branch = new_version + '\n';
    for (size_t i = 0; i < branch_content.size(); i++)
        new_branch += branch_content[i] + '\n';

    io::file(pending.src, std::ios::binary | std::ios::trunc, new_branch.data(), new_branch.size(), 1, error_message);

    CHECKERROR(error_message);

    std::cout << "Successfully created version " + new_version + '\n';

    paths.move_pending(pending);
    paths.move_pending({.type = PendingType::remove_conditional_exists, .dest = merge});
    paths.move_pending({.type = PendingType::remove_conditional_exists, .dest = conflict});
}

void version::create_tmp(
    Paths& paths, const std::filesystem::path& operation, const std::unordered_set<std::filesystem::path>& ignore, char** error_message) {
    const Pending               pending    = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = operation / filename_tmp};
    const std::filesystem::path object_dir = operation / foldername_object;

    if (!std::filesystem::is_directory(object_dir))
        std::filesystem::create_directories(object_dir);

    std::vector<std::filesystem::path> status;
    try {
        std::filesystem::recursive_directory_iterator iterator(paths.root);
        for (const std::filesystem::directory_entry& entry : iterator) {
            if (entry.is_directory() && entry.path().filename() == ".lvc") {
                iterator.disable_recursion_pending();
                continue;
            }
            std::filesystem::path relative = entry.path().lexically_relative(paths.root);
            if (ignore.contains(relative.string())) {
                if (entry.is_directory())
                    iterator.disable_recursion_pending();

                continue;
            }
            status.push_back(std::move(relative));
        }
    } catch (const std::filesystem::filesystem_error& error) {
        error_message_creator("Directory iteration failure", error_message);
        return;
    }

    Pending       stat_cache_pending = {.type = PendingType::rename, .src = paths.get_tmp_file()};
    std::ofstream stat_cache(stat_cache_pending.src, std::ios::binary | std::ios::trunc | std::ios::out);
    std::string   new_root_id = build(paths, object_dir, {}, status, {}, stat_cache, error_message);

    const std::string nl     = "\n";
    std::string       buffer = new_root_id + nl + "tmp snapshot" + nl + "lvc";

    std::string id;
    object::create(object_dir, TYPE_VERSION, buffer, id, error_message);
    io::file(pending.src, std::ios::binary | std::ios::trunc, id.data(), id.size(), 0, error_message);
    paths.move_pending(pending);

    stat_cache_pending.dest = paths.cache / id;
    paths.move_pending(stat_cache_pending);
}