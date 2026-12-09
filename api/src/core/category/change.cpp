#include <core.hpp>

void category::change(Paths& paths, const std::string& branch_name, std::string new_name, char** error_message) {
    const std::filesystem::path path    = paths.category / branch_name;
    const Pending               pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = path};
    io::file(pending.src, std::ios::binary | std::ios::trunc, new_name.data(), new_name.size(), 1, error_message);
    paths.move_pending(pending);
}