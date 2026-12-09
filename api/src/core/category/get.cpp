#include <core.hpp>

std::string category::get(Paths& paths, const std::string& branch_name, char** error_message) {
    return io::content(paths.category / branch_name, 0, error_message);
}