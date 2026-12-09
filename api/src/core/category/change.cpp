#include <core.hpp>

void category::change(Paths& paths, const std::string& branch_name, std::string new_name, char** error_message) {
    const Pending               pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.category / branch_name};
    io::file(pending.src, std::ios::binary | std::ios::trunc, new_name.data(), new_name.size(), 0, error_message);
    paths.move_pending(pending);
}