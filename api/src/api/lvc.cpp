#include <core.hpp>
#include <lvc.hpp>
#include <test.hpp>

extern "C" LVC_API void lvc_create(LvcCreateInput input, char** error_message) noexcept {
    const std::filesystem::path root = input.location;
    Paths                       paths((root / ".lvc").c_str(), true, error_message);
    if (std::filesystem::is_directory(paths.lvc)) {
        error_message_creator("Repository already exists", error_message);
        return;
    }
    if (input.clone_repository)
        repository::clone(paths, input.clone_repository, input.clone_versioning, error_message);
    if (!input.clone_versioning) {
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.lvc});
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.branch});
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.object});
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.local});
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.cache});
        paths.move_pending({.type = PendingType::create_directory, .dest = paths.category});
        repository::rename(paths, input.repository_name, error_message);
        branch::create(paths, input.branch_name, std::string{}, error_message);
        const Pending pending_branch = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.lvc / filename_default};
        io::file(pending_branch.src, std::ios::binary | std::ios::trunc, input.branch_name, charplen(input.branch_name), 0, error_message);
        paths.move_pending(pending_branch);
        const Pending pending_current = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.current};
        io::file(pending_current.src, std::ios::binary | std::ios::trunc, input.branch_name, charplen(input.branch_name), 0, error_message);
        paths.move_pending(pending_current);
    }
}

extern "C" LVC_API char* lvc_current(const char* lvc, char** error_message) noexcept {
    Paths       paths(lvc, false, error_message);
    std::string current = io::content(paths.current, 0, error_message);
    char*       out     = static_cast<char*>(malloc(current.size() + 1));
    memcpy(out, current.data(), current.size());
    out[current.size()] = '\0';
    return out;
}

extern "C" LVC_API void lvc_branch(const char* lvc, const char* branch_name, LVC_BOOL clean, char** error_message) noexcept {
    Paths       paths(lvc, false, error_message);
    std::string cpy;
    if (!clean)
        cpy = io::content(paths.current, 0, error_message);
    branch::create(paths, branch_name, cpy, error_message);
}

extern "C" LVC_API void
lvc_change_category(const char* lvc, const char* branch_name, const char* category_name, char** error_message) noexcept {
    Paths paths(lvc, false, error_message);
    category::change(paths, branch_name, category_name, error_message);
}

extern "C" LVC_API void lvc_goto(const char* lvc, const char* branch_name, char** error_message) noexcept {
    Paths paths(lvc, true, error_message);
    branch::_goto(paths, branch_name, error_message);
}

extern "C" LVC_API void lvc_default(const char* lvc, const char* branch_name, char** error_message) noexcept {
    Paths paths(lvc, false, error_message);
    branch::_default(paths, branch_name, error_message);
}

extern "C" LVC_API char** lvc_checkout(const char* lvc, char** error_message) noexcept {
    Paths                              paths(lvc, false, error_message);
    std::vector<std::filesystem::path> checkout = version::checkout(paths, error_message);
    return pathvector_to_charpp(checkout);
}

extern "C" LVC_API void lvc_version(const char* lvc, int argc, char* argv[], const char* author, char** error_message) noexcept {
    Paths       paths(lvc, true, error_message);
    Lines       input;
    std::string message;
    bool        message_exists = false;
    for (size_t i = 2; i < argc; i++) {
        if (!message_exists && !std::strcmp(argv[i], "desc")) {
            if (i + 1 >= argc) {
                error_message_creator("No description given.", error_message);
                return;
            }
            message        = std::move(argv[++i]);
            message_exists = true;
        } else {
            input.emplace_back(std::move(argv[i]));
        }
    }
    if (!message_exists || message.empty()) [[unlikely]] {
        error_message_creator("No description given.", error_message);
        return;
    }
    if (input.empty())
        input.emplace_back("/");
    version::create(paths, input, message, author, error_message);
}

extern "C" LVC_API LvcCategoryList* lvc_category_list(const char* lvc, char** error_message) noexcept {
    Paths paths(lvc, false, error_message);
    return category::list(paths, error_message);
}

extern "C" LVC_API void lvc_category_list_free(LvcCategoryList* list) noexcept {
    category::free_category_list(list);
}

extern "C" LVC_API LvcVersion* lvc_history(const char* lvc, const char* branch, char** error_message) noexcept {
    Paths paths(lvc, false, error_message);
    if (!std::filesystem::is_regular_file(paths.branch / branch)) {
        error_message_creator("branch does not exist", error_message);
        return {};
    }

    return version::history(paths, branch, error_message);
}

extern "C" LVC_API void lvc_history_free(LvcVersion* version) noexcept {
    version::history_free(version);
}

extern "C" LVC_API void lvc_terminal_conflict_solver(const char* lvc, char** error_message) noexcept {
    // TODO
    Paths paths(lvc, false, error_message);
}

extern "C" LVC_API void lvc_diff(const char* lvc, int argc, char* argv[], char** error_message) noexcept {
    Paths paths(lvc, false, error_message);

    const std::string           branch_name    = io::content(paths.current, 0, error_message);
    const std::filesystem::path branch         = paths.branch / branch_name;
    const Lines                 branch_content = io::content_lines(branch, 1, error_message);

    if (branch_content.empty()) {
        error_message_creator("Empty branch, nothing to diff", error_message);
        return;
    }

    const std::string version_id      = branch_content[0];
    const Lines       version_content = io::content_lines(paths.object / version_id, 1, error_message);
    const Lines       raw_ignore      = io::content_lines(paths.ignore, 0, error_message);
    const std::string tree_id         = version_content.empty() ? std::string{} : version_content[VERSION_ROOT_TREE];
    TreeMap           tree_map        = version::tree_content_map(paths.object, tree_id, error_message);
    VersionMap        version         = version::map_all_objects(tree_id, tree_map, error_message);

    Lines raw_input;
    raw_input.reserve(argc - 2);
    for (size_t i = 2; i < argc; i++)
        raw_input.push_back(argv[i]);

    std::vector<std::filesystem::path>        input  = paths.resolve(raw_input, version_id, tree_id, tree_map, 1, 0, 1);
    std::vector<std::filesystem::path>        ignore = paths.resolve(raw_ignore, {}, {}, {}, 1, 0, 0);
    std::unordered_set<std::filesystem::path> ignore_set(ignore.begin(), ignore.end());

    std::erase_if(input, [&ignore_set](const std::filesystem::path& entry) { return ignore_set.contains(entry); });

    for (std::filesystem::path& path : input) {
        const auto it = version.find(path);
        if (path.native().starts_with(PREFIX_DELETED)) {
            path = path.native().substr(std::strlen(PREFIX_DELETED));
            std::cout << "Deleted " << path.string() << '\n';
        } else if (it == version.end()) {
            std::cout << "Created " + path.string() + "\n";
        } else {
            object::info& info = it->second;
            const Lines   base = io::content_lines(paths.object / info.id, 1, error_message);
            const Lines   side = io::content_lines(paths.root / path, 0, error_message);
            print_diff(base, side, path);
        }
    }
}

extern "C" LVC_API LvcConflictArray*
lvc_merge(const char* lvc, const char* src_branch_name, const char* src_lvc, char** error_message) noexcept {
    Paths             paths(lvc, false, error_message);
    const std::string dest_branch_name = io::content(paths.current, 0, error_message);
    return operation::merge(paths, src_branch_name, dest_branch_name, src_lvc, error_message);
}

extern "C" LVC_API void
lvc_revert(const char* lvc, const char* version_id, size_t input_count, char** input, char** error_message) noexcept {
    Paths paths(lvc, true, error_message);
    Lines input_vector;
    if (input_count != 0) {
        input_vector.reserve(input_count);
        for (size_t i = 0; i < input_count; i++)
            input_vector.push_back(input[i]);
    } else
        input_vector.push_back("*");
    operation::revert(paths, version_id, input_vector, error_message);
}

extern "C" LVC_API char* lvc_latest_version(const char* lvc, char** error_message) noexcept {
    Paths       paths(lvc, false, error_message);
    std::string current = io::content(paths.current, 0, error_message);
    Lines       branch  = io::content_lines(paths.branch / current, 1, error_message);
    if (branch.empty())
        return NULL;
    char* id = reinterpret_cast<char*>(malloc(65));
    memcpy(id, branch[0].c_str(), 65);
    return id;
}

extern "C" LVC_API void lvc_push_local(const char* lvc, const char* tmp_lvc, char** error_message) noexcept {
    // TODO
    Paths paths(lvc, false, error_message);
}

extern "C" LVC_API void lvc_push_server(const char* lvc, char** error_message) noexcept {
    // TODO
    Paths paths(lvc, false, error_message);
}

extern "C" LVC_API LVC_BOOL lvc_version_exists(const char* lvc, const char* id, char** error_message) noexcept {
    std::filesystem::path lvc_path = lvc;
    std::filesystem::path version  = lvc_path / foldername_object / id;
    return std::filesystem::is_regular_file(version);
}

extern "C" LVC_API LVC_BOOL lvc_branch_exists(const char* lvc, const char* name, char** error_message) noexcept {
    Paths paths(lvc, false, error_message);
    return std::filesystem::is_regular_file(paths.branch / name);
}

extern "C" LVC_API void lvc_free_charpp(char** arr) noexcept {
    free_charpp(arr);
}

extern "C" LVC_API void lvc_run_tests(char** error_message) noexcept {
    if (!test::diff())
        error_message_creator("DIFF TESTS FAILED", error_message);
    if (!test::merge())
        error_message_creator("MERGE TESTS FAILED", error_message);
    if (!test::sha256())
        error_message_creator("SHA256 TESTS FAILED", error_message);
}