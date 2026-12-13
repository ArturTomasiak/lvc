#include <app.hpp>

bool lvc::revert(int argc, char* argv[]) {
    std::filesystem::path lvc;
    if (!helper::find_repository(lvc, std::filesystem::current_path())) {
        helper::error("Couldn't find LVC repository");
        return 0;
    }

    std::string id;
    uint8_t     argcdiff;

    if (argc < 3) {
        argcdiff      = 2;
        char* id_heap = lvc_latest_version(lvc.c_str(), &error_message);
        if (id_heap == NULL) {
            helper::error("Empty branch");
            return 0;
        }
        id = id_heap;
        free(id_heap);
    } else {
        argcdiff = 3;
        id       = argv[2];
    }
    if (!lvc_version_exists(lvc.c_str(), id.c_str(), &error_message)) {
        helper::error("Invalid version id " + id);
        return 0;
    }

    lvc_revert(lvc.c_str(), id.c_str(), argc - argcdiff, argv + argcdiff, &error_message);
    return error_message == 0;
}