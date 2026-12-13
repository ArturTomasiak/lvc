#include "core.hpp"

bool branch::changed_since_ver(
    Paths& paths, const std::vector<object::info>& objects_version, const std::unordered_set<std::filesystem::path>& ignore_set,
    char** error_message) {
    const std::vector<object::info> working = branch::all_objects(paths, error_message);

    std::unordered_map<std::filesystem::path, const object::info*> by_path;
    by_path.reserve(working.size());
    for (const object::info& object : working)
        if (!ignore_set.contains(object.path))
            by_path.emplace(object.path, &object);

    for (const object::info& expected : objects_version) {
        if (ignore_set.contains(expected.path))
            continue;

        const auto it = by_path.find(expected.path);
        if (it == by_path.end())
            return true;

        const object::info& actual = *it->second;

        if (actual.type != expected.type)
            return true;

        if (expected.type == object::type::blob && actual.id != expected.id)
            return true;

        by_path.erase(it);
    }

    return !by_path.empty();
}