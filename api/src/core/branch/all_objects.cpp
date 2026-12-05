#include <core.hpp>

std::vector<object::info> branch::all_objects(Paths& paths, char** error_message) {
    std::vector<object::info> out;
    out.reserve(PREALLOCATE);

    try {
        std::filesystem::recursive_directory_iterator iterator(paths.root);
        std::filesystem::recursive_directory_iterator end;

        for (; iterator != end; ++iterator) {
            const auto& entry = *iterator;
            if (entry.is_directory() && entry.path().filename() == ".lvc") {
                iterator.disable_recursion_pending();
                continue;
            }

            object::info object;
            object.path  = entry.path().lexically_relative(paths.root);
            object.type  = std::filesystem::is_regular_file(entry.path()) ? object::type::blob : object::type::tree;
            object.stamp = lvc_stamp(entry.last_write_time());

            if (object.type == object::type::blob) {
                object.stamp = lvc_stamp(entry.last_write_time());

                std::string buffer = io::content(entry.path(), 0, 0, error_message);
                insert_pattern(buffer, TYPE_BLOB, nullptr);

                char id[65];
                sha256(buffer.data(), buffer.size(), id);
                object.id = id;
            }

            out.push_back(std::move(object));
        }
    } catch (const std::filesystem::filesystem_error& error) {
        error_message_creator("Directory iteration failure", error_message);
    }

    return out;
}