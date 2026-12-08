#include <algorithm>
#include <core.hpp>
#include <paths.hpp>
#include <sys/stat.h>

using VersionMap = std::unordered_map<std::filesystem::path, object::info>;
using CacheMap   = std::unordered_map<std::filesystem::path, stat_cache>;

struct ProcessedInput {
    bool                     root      = false;
    bool                     directory = false;
    std::vector<std::string> path_components;
};

static void
process_input(const std::vector<std::string>& inputs, std::vector<ProcessedInput>& included, std::vector<ProcessedInput>& excluded) {
    std::string       component;
    std::stringstream stream;
    for (std::string input : inputs) {
        input.erase(0, input.find_first_not_of(' '));
        input.erase(input.find_last_not_of(' ') + 1);

        if (input.empty() || input == "!")
            continue;
        ProcessedInput processed;
        bool           exclude = input.front() == '!';
        if (exclude) {
            input.erase(0, 1);
        }
        processed.root      = input.front() == '/';
        processed.directory = input.back() == '/';
        processed.path_components.reserve(PREALLOCATE_SMALL);
        stream.clear();
        stream.str(input);
        while (std::getline(stream, component, '/')) {
            if (component.empty())
                continue;
            if (component == "..")
                goto invalid;
            processed.path_components.push_back(component);
        }
        (exclude ? excluded : included).push_back(std::move(processed));
    invalid:;
    }
}

static bool match_glob(std::string_view pattern, std::string_view text) {
    constexpr size_t no_star = std::string_view::npos;

    size_t pattern_pos = 0;
    size_t text_pos    = 0;
    size_t star_pos    = no_star;
    size_t retry_pos   = 0;

    while (text_pos < text.size()) {
        if (pattern_pos < pattern.size() && pattern[pattern_pos] == '*') {
            star_pos  = pattern_pos++;
            retry_pos = text_pos;
        } else if (pattern_pos < pattern.size() && (pattern[pattern_pos] == '?' || pattern[pattern_pos] == text[text_pos])) {
            ++pattern_pos;
            ++text_pos;
        } else if (star_pos != no_star) {
            pattern_pos = star_pos + 1;
            text_pos    = ++retry_pos;
        } else {
            return false;
        }
    }

    while (pattern_pos < pattern.size() && pattern[pattern_pos] == '*')
        pattern_pos++;

    return pattern_pos == pattern.size();
}

static bool matches_target(
    const ProcessedInput& rule, const std::vector<std::string>& target, size_t target_component_count, bool target_is_directory) {
    const size_t pattern_count = rule.path_components.size();
    if (pattern_count == 0) {
        return target_is_directory && target_component_count == 0;
    }
    if (pattern_count > target_component_count)
        return false;

    size_t target_begin = 0;

    if (!rule.root)
        target_begin = target_component_count - pattern_count;
    else if (pattern_count != target_component_count)
        return false;

    for (size_t i = 0; i < pattern_count; i++)
        if (!match_glob(rule.path_components[i], target[target_begin + i]))
            return false;

    return true;
}

static bool rule_selects_file(const ProcessedInput& rule, const std::vector<std::string>& file_components) {
    if (matches_target(rule, file_components, file_components.size(), rule.directory))
        return true;

    for (size_t count = 0; count < file_components.size(); count++)
        if (matches_target(rule, file_components, count, true))
            return true;

    return false;
}

static bool match(
    const std::filesystem::path& relative_path, const std::vector<ProcessedInput>& included, const std::vector<ProcessedInput>& excluded,
    bool& excluded_match) {
    excluded_match = false;
    std::vector<std::string> components;
    components.reserve(PREALLOCATE_SMALL);

    for (const std::filesystem::path& component : relative_path)
        components.push_back(component.generic_string());

    const bool included_match =
        std::any_of(included.begin(), included.end(), [&](const ProcessedInput& rule) { return rule_selects_file(rule, components); });

    if (included_match) {
        excluded_match =
            std::any_of(excluded.begin(), excluded.end(), [&](const ProcessedInput& rule) { return rule_selects_file(rule, components); });
        return !excluded_match;
    }
    return false;
}

static std::vector<std::filesystem::path> resolve_processed(
    Paths& paths, const std::vector<ProcessedInput>& included, const std::vector<ProcessedInput>& excluded, VersionMap& version,
    CacheMap& cache, bool prefix_deleted, bool include_folders, bool only_changed, char** error_message) {
    std::vector<std::filesystem::path> result;
    result.reserve(PREALLOCATE);
    std::unordered_set<std::filesystem::path> working_dir;
    bool                                      excluded_match;

    if (included.empty())
        return result;

    try {
        std::filesystem::recursive_directory_iterator iterator(paths.root);
        for (const std::filesystem::directory_entry& entry : iterator) {
            const std::filesystem::path relative_path = entry.path().lexically_relative(paths.root);
            if (entry.is_directory() && relative_path == ".lvc") {
                iterator.disable_recursion_pending();
                continue;
            }

            if (only_changed && entry.is_regular_file()) {
                const auto it = cache.find(relative_path);
                if (it != cache.end()) {
                    stat_cache& cache = it->second;
                    struct stat s{};
                    if (stat(entry.path().c_str(), &s) != 0) {
                        error_message_creator("Failed to get file metadata: " + entry.path().string(), error_message);
                        return result;
                    }
                    if (cache.mtime_sec == s.st_mtim.tv_sec && cache.ctime_sec == s.st_ctim.tv_sec && cache.ino == s.st_ino &&
                        cache.dev == s.st_dev && cache.uid == s.st_uid && cache.gid == s.st_gid && cache.mode == s.st_mode &&
                        cache.size == s.st_size)
                        continue;
                }
            }

            version.erase(relative_path);

            if (!include_folders && entry.is_directory())
                continue;

            if (!match(relative_path, included, excluded, excluded_match)) {
                if (excluded_match)
                    iterator.disable_recursion_pending();
                continue;
            }
            result.push_back(std::move(relative_path));
        }
    } catch (const std::filesystem::filesystem_error& error) {
        error_message_creator("Directory iteration failure", error_message);
        return {};
    }

    if (version.empty())
        return result;

    for (auto it = version.begin(); it != version.end(); it++) {
        object::info& object = it->second;
        if (!working_dir.contains(object.path)) {
            if (match(object.path, included, excluded, excluded_match)) {
                if (prefix_deleted)
                    result.emplace_back(PREFIX_DELETED) += object.path;
                else
                    result.push_back(std::move(object.path));
            }
        }
    }

    return result;
}

static CacheMap cache_map_create(const std::filesystem::path& cache, const std::string& version_id, char** error_message) {
    const std::filesystem::path path = cache / version_id;
    if (!std::filesystem::exists(path))
        return {};
    CacheMap cache_map;
    cache_map.reserve(PREALLOCATE);
    std::vector<std::string> content = io::content_lines(path, 0, 0, error_message);
    for (std::string& line : content) {
        stat_cache            cache;
        const size_t          first   = line.find(' ');
        const size_t          second  = line.find(' ', first + 1);
        const size_t          third   = line.find(' ', second + 1);
        const size_t          fourth  = line.find(' ', third + 1);
        const size_t          fifth   = line.find(' ', fourth + 1);
        const size_t          sixth   = line.find(' ', fifth + 1);
        const size_t          seventh = line.find(' ', sixth + 1);
        const size_t          eighth  = line.find(' ', seventh + 1);
        std::filesystem::path path    = line.substr(0, first);
        cache.mtime_sec               = std::stoll(line.substr(first + 1, second - first - 1));
        cache.ctime_sec               = std::stoll(line.substr(second + 1, third - second - 1));
        cache.ino                     = std::stoll(line.substr(third + 1, fourth - third - 1));
        cache.dev                     = std::stoll(line.substr(fourth + 1, fifth - fourth - 1));
        cache.uid                     = std::stoll(line.substr(fifth + 1, sixth - fifth - 1));
        cache.gid                     = std::stoll(line.substr(sixth + 1, seventh - sixth - 1));
        cache.mode                    = std::stoll(line.substr(seventh + 1, eighth - seventh - 1));
        cache.size                    = std::stoll(line.substr(eighth + 1));
        cache_map.insert({std::move(path), std::move(cache)});
    }
    return cache_map;
}

std::vector<std::filesystem::path> Paths::resolve(
    const std::vector<std::string>& inputs, const std::string& version_id, const std::string& tree_id, const TreeMap& tree_map,
    bool prefix_deleted, bool include_folders, bool only_changed) {
    std::vector<ProcessedInput> included;
    std::vector<ProcessedInput> excluded;
    included.reserve(inputs.size());
    excluded.reserve(inputs.size());
    process_input(inputs, included, excluded);

    VersionMap version   = version::map_all_objects(*this, tree_id, tree_map, error_message);
    CacheMap cache_map;
    if (only_changed)
        cache_map = cache_map_create(cache, version_id, error_message);

    return resolve_processed(*this, included, excluded, version, cache_map, prefix_deleted, include_folders, only_changed, error_message);
}