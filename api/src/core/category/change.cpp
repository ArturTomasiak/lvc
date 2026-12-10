#include <core.hpp>

void category::change(Paths& paths, const std::string& branch_name, std::string new_name, char** error_message) {
    if (!std::filesystem::exists(paths.branch / branch_name)) {
        error_message_creator("Branch " + branch_name + " doesn't exist", error_message);
        return;
    }
    const Pending pending = {.type = PendingType::rename, .src = paths.get_tmp_file(), .dest = paths.category / branch_name};
    io::file(pending.src, std::ios::binary | std::ios::trunc, new_name.data(), new_name.size(), 0, error_message);
    paths.move_pending(pending);
}