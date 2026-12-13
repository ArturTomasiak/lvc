#include <core.hpp>

std::string category::get(Paths& paths, const std::string& branch_name, char** error_message) {
    const std::filesystem::path path = paths.category / branch_name;
    if (!std::filesystem::exists(path))
        return {};
    return io::content(path, 0, error_message);
}