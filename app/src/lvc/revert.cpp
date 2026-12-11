#include <app.hpp>

bool lvc::revert(int argc, char* argv[]) {
    std::filesystem::path lvc;
    if (!helper::find_repository(lvc, std::filesystem::current_path())) {
        helper::error("Couldn't find LVC repository");
        return 0;
    }

    std::string id;

    if (argc < 3) {
        char* id_heap = lvc_latest_version(lvc.c_str(), &error_message);
        id            = id_heap;
        free(id_heap);
    } else
        id = argv[2];

    if (!lvc_version_exists(lvc.c_str(), argv[2], &error_message)) {
        helper::error("Invalid version id " + id);
        return 0;
    }

    lvc_revert(lvc.c_str(), id.c_str(), argc - 3, argv + 3, &error_message);
    return error_message == 0;
}