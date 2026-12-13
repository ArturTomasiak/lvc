#include <core.hpp>

static void copy_tree_objects(Paths& dest_paths, Paths& src_paths, const std::string& tree_id, char** error_message) {
    const Pending pending_tree = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = dest_paths.object / tree_id};

    const std::filesystem::path tree    = src_paths.object / tree_id;
    const Lines                 content = io::content_lines(tree, 1, error_message);

    for (const std::string& line : content) {
        const size_t      id_pos = line.find(' ');
        const std::string type   = line.substr(0, id_pos);
        const std::string id     = line.substr(id_pos + 1, 64);
        if (type == TYPE_BLOB) {
            const Pending pending = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = dest_paths.object / id};
            if (std::filesystem::is_regular_file(pending.dest))
                continue;
            const std::string buffer = io::content(src_paths.object / id, 0, error_message);
            io::file(pending.src, std::ios::binary | std::ios::trunc, buffer.data(), buffer.size(), 0, error_message);
            dest_paths.move_pending(pending);
        } else if (type == TYPE_TREE) {
            copy_tree_objects(dest_paths, src_paths, id, error_message);
        }
    }

    const std::string buffer = io::content(tree, 0, error_message);
    io::file(pending_tree.src, std::ios::binary | std::ios::trunc, buffer.data(), buffer.size(), 0, error_message);
    dest_paths.move_pending(pending_tree);
}

static void copy_version_objects(Paths& dest_paths, Paths& src_paths, const std::string& id, char** error_message) {
    const Pending pending = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = dest_paths.object / id};

    const std::filesystem::path src_path = src_paths.object / id;
    const std::string           version  = io::content(src_path, 1, error_message);
    if (version.empty()) {
        error_message_creator("Couldn't read object from src: " + src_path.generic_string(), error_message);
        return;
    }

    const std::string tree = version.substr(0, version.find('\n'));

    copy_tree_objects(dest_paths, src_paths, tree, error_message);

    io::file(pending.src, std::ios::binary | std::ios::trunc, version.data(), version.size(), 1, error_message);
    dest_paths.move_pending(pending);

    const std::string cache_name = tree + postfix_tree_cache;
    const Pending     cache      = {
                 .type = PendingType::rename,
                 .src  = dest_paths.get_tmp_file(),
                 .dest = dest_paths.object / cache_name,
    };
    std::error_code ec;
    if (!std::filesystem::copy_file(src_paths.object / cache_name, cache.src, ec)) {
        error_message_creator("Failed to import tree cache " + cache_name + ": " + ec.message(), error_message);
        return;
    }
    dest_paths.move_pending(cache);
}

static bool is_binary(const std::string& buffer) {
    size_t index = 0;
    while (index <= 100 && index < buffer.size())
        if (buffer[index++] == '\0')
            return true;
    return false;
}

static void add_path(LvcConflictArray* out, const std::filesystem::path& path, char** error_message) {
    if (out->len == out->alloc) {
        out->alloc *= 2;
        out->paths = static_cast<char**>(realloc(out->paths, out->alloc * sizeof(char*)));
        CHECKALLOC(out->paths, error_message);
    }
    size_t len = charplen(path.c_str()) + 1;
    char*  str = static_cast<char*>(malloc(len));
    CHECKALLOC(str, error_message);
    memcpy(str, path.c_str(), len);
    out->paths[out->len] = str;
    out->len++;
}

static void existance_conflict(
    Paths& paths, LvcConflictArray* out, const std::filesystem::path& dest, const std::string& buffer, bool ours, char** error_message) {
    const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.root / dest};
    std::ofstream file(pending.src, std::ios::binary | std::ios::trunc | std::ios::out);
    file << ours_label << '\n';
    if (ours)
        file << buffer << '\n';
    file << theirs_label << '\n';
    if (!ours)
        file << buffer << '\n';
    file << end_label << '\n';
    file.close();
    add_path(out, dest, error_message);
    paths.move_pending(pending);
}

LvcConflictArray* operation::merge(
    Paths& dest_paths, const std::string& src_branch_name, const std::string& dest_branch_name, const char* src_lvc, char** error_message) {
    Paths             src_paths(src_lvc == 0 ? dest_paths.lvc.c_str() : src_lvc, false, error_message);
    LvcConflictArray* out                     = NULL;
    out                                       = static_cast<LvcConflictArray*>(malloc(sizeof(LvcConflictArray)));
    out->len                                  = 0;
    out->alloc                                = 10;
    out->paths                                = static_cast<char**>(malloc(out->alloc * sizeof(char*)));
    const std::filesystem::path src_branch    = src_paths.branch / src_branch_name;
    const std::filesystem::path dest_branch   = dest_paths.branch / dest_branch_name;
    const std::filesystem::path conflict_path = dest_paths.local / dest_branch_name / filename_conflict;

    Lines src_versions;
    Lines dest_versions;
    branch::all_versions(src_paths, src_branch, src_versions, error_message);
    branch::all_versions(dest_paths, dest_branch, dest_versions, error_message);

    if (src_versions.empty()) [[unlikely]] {
        error_message_creator("Branch " + src_branch_name + " has no version history", error_message);
        return out;
    }

    if (dest_versions.empty()) [[unlikely]] {
        error_message_creator("Branch " + dest_branch_name + " has no version history", error_message);
        return out;
    }

    const std::string src_id     = src_versions[0];
    const std::string dest_id    = dest_versions[0];
    bool              up_to_date = true;
    bool              remote_src = dest_paths.root != src_paths.root;
    std::string       common_id;
    std::error_code   ec;
    CHECKERROR(error_message, out);

    if (!conflicts_handled(dest_paths.root, conflict_path, error_message)) [[unlikely]] {
        error_message_creator("Unhandled conflicts. Use lvc conflict for the list of conflicts.", error_message);
        return out;
    }

    for (const std::string& src_version : src_versions) {
        if (std::find(dest_versions.begin(), dest_versions.end(), src_version) != dest_versions.end()) {
            common_id = src_version;
            break;
        }
    }

    const std::string merge_buffer = src_branch_name + '\n' + src_id + '\n' + common_id;

    Lines       src_content     = io::content_lines(src_paths.object / src_id, 1, error_message);
    std::string src_tree_id     = src_content.empty() ? std::string{} : src_content[VERSION_ROOT_TREE];
    TreeMap     src_tree_map    = version::tree_content_map(src_paths.object, src_tree_id, error_message);
    Lines       dest_content    = io::content_lines(dest_paths.object / dest_id, 1, error_message);
    std::string dest_tree_id    = dest_content.empty() ? std::string{} : dest_content[VERSION_ROOT_TREE];
    TreeMap     dest_tree_map   = version::tree_content_map(dest_paths.object, dest_tree_id, error_message);
    Lines       common_content  = io::content_lines(dest_paths.object / common_id, 1, error_message);
    std::string common_tree_id  = common_content.empty() ? std::string{} : common_content[VERSION_ROOT_TREE];
    TreeMap     common_tree_map = version::tree_content_map(dest_paths.object, common_tree_id, error_message);

    VersionMap dest_map;
    VersionMap src_map;
    VersionMap common_map = common_id.empty() ? VersionMap{} : version::map_all_objects(common_tree_id, common_tree_map, error_message);
    std::vector<std::filesystem::path> all_paths;

    {
        const std::vector<std::filesystem::path> dest_ignore =
            std::filesystem::exists(dest_paths.ignore)
                ? dest_paths.resolve(io::content_lines(dest_paths.ignore, 0, error_message), dest_id, dest_tree_id, dest_tree_map, 0, 1, 0)
                : std::vector<std::filesystem::path>{};
        const std::unordered_set<std::filesystem::path> dest_ignore_set{dest_ignore.begin(), dest_ignore.end()};
        const std::vector<object::info> dest_objects = version::all_objects(dest_tree_id, dest_tree_map, dest_ignore_set, error_message);

        const std::vector<std::filesystem::path> src_ignore =
            std::filesystem::exists(src_paths.ignore)
                ? src_paths.resolve(io::content_lines(src_paths.ignore, 0, error_message), src_id, src_tree_id, src_tree_map, 0, 1, 0)
                : std::vector<std::filesystem::path>{};
        const std::unordered_set<std::filesystem::path> src_ignore_set{src_ignore.begin(), src_ignore.end()};
        const std::vector<object::info> src_objects = version::all_objects(src_tree_id, src_tree_map, src_ignore_set, error_message);

        if (branch::changed_since_ver(dest_paths, dest_objects, dest_ignore_set, error_message)) {
            error_message_creator("Unsaved changes. Create a new version before merging.", error_message);
            return out;
        }

        dest_map.reserve(dest_objects.size());
        src_map.reserve(src_objects.size());
        all_paths.reserve(dest_objects.size() + src_objects.size());

        for (const object::info& object : dest_objects) {
            dest_map.insert({object.path, object});
            all_paths.emplace_back(std::move(object.path));
        }
        for (const object::info& object : src_objects) {
            src_map.insert({object.path, object});
            if (!dest_map.contains(object.path))
                all_paths.emplace_back(std::move(object.path));
        }
    }
    CHECKERROR(error_message, out);

    if (remote_src)
        for (const std::string& id : src_versions)
            copy_version_objects(dest_paths, src_paths, id, error_message);

    for (const std::filesystem::path& path : all_paths) {
        const auto dest_it   = dest_map.find(path);
        const auto src_it    = src_map.find(path);
        const auto common_it = common_map.find(path);

        const object::info* dest   = dest_it == dest_map.end() ? nullptr : &dest_it->second;
        const object::info* src    = src_it == src_map.end() ? nullptr : &src_it->second;
        const object::info* common = common_it == common_map.end() ? nullptr : &common_it->second;

        bool        dest_binary = false;
        bool        src_binary  = false;
        bool        dest_tree   = false;
        bool        src_tree    = false;
        Lines       dest_lines;
        Lines       src_lines;
        Lines       common_lines;
        std::string dest_buffer;
        std::string src_buffer;

        if (dest) {
            dest_tree   = dest->type == object::type::tree;
            dest_buffer = io::content(dest_paths.object / dest->id, 1, error_message);
            if (is_binary(dest_buffer)) {
                dest_binary = true;
            } else {
                std::istringstream stream(dest_buffer);
                dest_lines = io::stream_to_lines(stream);
            }
        }
        if (src) {
            src_tree   = src->type == object::type::tree;
            src_buffer = io::content(src_paths.object / src->id, 1, error_message);
            if (is_binary(src_buffer)) {
                src_binary = true;
            } else {
                std::istringstream stream(src_buffer);
                src_lines = io::stream_to_lines(stream);
            }
        }
        if (common) {
            const std::string buffer = io::content(dest_paths.object / common->id, 1, error_message);
            if (!is_binary(buffer)) {
                std::istringstream stream(std::move(buffer));
                common_lines = io::stream_to_lines(stream);
            }
        }

        if (dest && src && !dest_tree && !src_tree) {
            if (dest->id == src->id)
                continue;
            if (common && src->id == common->id)
                continue;

            up_to_date            = false;
            const Pending pending = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = dest_paths.root / dest->path};

            if (common && dest->id == common->id) {
                io::file(pending.src, std::ios::binary | std::ios::trunc, src_buffer.data(), src_buffer.size(), 0, error_message);
                dest_paths.move_pending(pending);
                continue;
            }

            if (src_binary || dest_binary) {
                std::cout << "CONFLICT: ASSUMED OURS: " << dest->path << '\n';
                add_path(out, dest->path, error_message);
                continue;
            }

            const bool conflict = merge3(pending.src, common_lines, dest_lines, src_lines);
            dest_paths.move_pending(pending);
            if (conflict) {
                add_path(out, dest->path, error_message);
                std::cout << "CONFLICT: " << src->path << '\n';
            } else
                std::cout << "MERGED: " << dest->path << '\n';
        }

        else if (dest && !dest_tree) {
            if (common) {
                up_to_date = false;
                if (dest->id == common->id) {
                    dest_paths.move_pending({.type = PendingType::remove, .dest = dest_paths.root / dest->path});
                    std::cout << "REMOVED: " << dest->path << '\n';
                } else {
                    add_path(out, dest->path, error_message);
                    std::cout << "CONFLICT: OURS MODIFIED THEIRS REMOVED, ASSUMED OURS: " << dest->path << '\n';
                }
            }
        }

        else if (src && !src_tree) {
            if (common && src->id == common->id) {
            } else {
                up_to_date            = false;
                const Pending pending = {
                    .type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = dest_paths.root / src->path};

                io::file(pending.src, std::ios::binary | std::ios::trunc, src_buffer.data(), src_buffer.size(), 0, error_message);

                dest_paths.move_pending({.type = PendingType::create_directories_conditional, .dest = pending.dest.parent_path()});
                dest_paths.move_pending(pending);

                if (common) {
                    add_path(out, src->path, error_message);
                    std::cout << "CONFLICT: THEIRS MODIFIED OURS REMOVED, ASSUMED THEIRS: " << src->path << '\n';
                } else
                    std::cout << "NEW: " << src->path << '\n';
            }
        }
    }

    if (up_to_date) {
        std::cout << "Already up to date with " << src_branch_name << '\n';
        return out;
    }

    const Pending operation = {.type = PendingType::create_directory_conditional, .dest = dest_paths.local / dest_branch_name};
    const Pending merge     = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = operation.dest / filename_merge};
    const Pending conflict  = {.type = PendingType::rename, .src = dest_paths.get_tmp_file(), .dest = operation.dest / filename_conflict};
    dest_paths.move_pending(operation);

    io::file(merge.src, std::ios::binary | std::ios::trunc, merge_buffer.data(), merge_buffer.size(), 0, error_message);
    dest_paths.move_pending(merge);

    if (out->len != 0) {
        std::ofstream conflict_stream(conflict.src, std::ios::binary | std::ios::trunc | std::ios::out);
        for (size_t i = 0; i < out->len; i++) {
            conflict_stream << out->paths[i];
            conflict_stream << '\n';
        }
        conflict_stream.close();
        dest_paths.move_pending(conflict);
    }

    return out;
}