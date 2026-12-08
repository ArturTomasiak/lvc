#pragma once
#include <algorithm>
#include <iostream>
#include <unordered_map>
#include <unordered_set>

#include <diff.hpp>
#include <helper.hpp>
#include <lvc.hpp>
#include <paths.hpp>

using TreeMap = std::unordered_map<std::string, std::vector<std::string>>;

struct stat_cache {
    int32_t mtime_sec;
    int32_t ctime_sec;
    int32_t ino;
    int32_t dev;
    int32_t uid;
    int32_t gid;
    int32_t mode;
    int32_t size;
};

namespace category {
    void             change(Paths& paths, std::string branch_name, const char* name, char** error_message);
    std::string      get(const std::string& pattern);
    LvcCategoryList* list(Paths& paths, char** error_message);
    void             free_category_list(LvcCategoryList* list);
}

namespace operation {
    bool conflicts_handled(const std::filesystem::path& root_path, const std::filesystem::path& conflict_path, char** error_message);
    void revert(Paths& paths, std::string version_id, std::vector<std::string>& input_raw, char** error_message);
    LvcConflictArray* merge(
        Paths& dest_paths, const std::string& src_branch_name, const std::string& dest_branch_name, const char* src_lvc,
        char** error_message);
}

namespace object {
    enum class type : uint8_t { version, blob, tree, prepare, branch };

    struct info {
        object::type          type;
        std::string           id;
        std::filesystem::path path;
    };

    void create(const std::filesystem::path& object, std::string type, std::string& content, std::string& out_id, char** error_message);
    bool exists(Paths& paths, char id[65]);
}

namespace repository {
    void clone(Paths& paths, std::string path, bool clone_versioning, char** error_message);
    void rename(Paths& paths, const char* name, char** error_message);
    void storage_template(Paths& paths, StorageBehaviour option, char** error_message);
}

namespace version {
    void create(Paths& paths, const std::vector<std::string>& input_raw, std::string message, std::string author, char** error_message);
    void create_tmp(
        Paths& paths, const std::filesystem::path& operation, const std::unordered_set<std::filesystem::path>& ignore,
        char** error_message);

    std::vector<std::filesystem::path> checkout(Paths& paths, char** error_message);

    LvcVersion* history(Paths& paths, const std::string& branch_name, char** error_message, std::string from = "", std::string to = "");
    void        history_free(LvcVersion* version);

    std::unordered_set<std::string>
    all_ids(Paths& paths, const std::string& id, std::unordered_set<std::string_view> ignore, char** error_message);
    std::vector<object::info> all_objects(
        const std::filesystem::path& object, const std::string& tree_id, const TreeMap& tree_map,
        const std::unordered_set<std::string_view>& ignore, char** error_message);
    std::unordered_map<std::filesystem::path, object::info>
            map_all_objects(Paths& paths, const std::string& root_tree, const TreeMap& tree_map, char** error_message);
    TreeMap tree_content_map(const std::filesystem::path& object, const std::string& root_tree, char** error_message);
}

namespace branch {
    void create(Paths& paths, std::string branch_name, std::string copy_branch_name, char** error_message);
    void _goto(Paths& paths, std::string dest_name, char** error_message);
    void _default(Paths& paths, const char* branch_name, char** error_message);
    bool changed_since_ver(Paths& paths, const std::vector<object::info>& objects_version, char** error_message);
    void all_versions(
        Paths& paths, const std::string& branch_path, std::vector<std::string>& dest, char** error_message, std::string from = "",
        std::string to = "");

    std::vector<object::info> all_objects(Paths& paths, char** error_message);
}

inline void free_charpp(char** arr) {
    if (!arr)
        return;
    for (size_t i = 0; arr[i]; i++)
        free(arr[i]);
    free(arr);
}

inline char** strvector_to_charpp(const std::vector<std::string>& vector) {
    char** result = static_cast<char**>(calloc((vector.size() + 1), sizeof(char*)));
    if (result) {
        char** copy = result;
        for (std::string_view str : vector) {
            *copy = static_cast<char*>(malloc(str.size() + 1));
            if (!copy) {
                free_charpp(result);
                return 0;
            }
            memcpy(*copy, str.data(), str.size());
            (*copy)[str.size()] = '\0';
            copy++;
        }
        *copy = 0;
    }
    return result;
}

inline char** pathvector_to_charpp(const std::vector<std::filesystem::path>& vector) {
    char** result = static_cast<char**>(calloc((vector.size() + 1), sizeof(char*)));
    if (result) {
        char** copy = result;
        for (std::string str : vector) {
            *copy = static_cast<char*>(malloc(str.size() + 1));
            if (!copy) {
                free_charpp(result);
                return 0;
            }
            memcpy(*copy, str.data(), str.size());
            (*copy)[str.size()] = '\0';
            copy++;
        }
        *copy = 0;
    }
    return result;
}

inline size_t charplen(const char* str) {
    size_t len = 0;
    while (*str++)
        len++;
    return len;
}

inline bool charpcmp(const char* str1, const char* str2) {
    while (*str1 && *str2)
        if (*str1++ != *str2++)
            return 0;
    return *str1 == *str2;
}

inline constexpr char DEFAULT_HYBRID_STORAGE[] =
    R"LVC(# Format: <size in MB> <extension>

# Compressed raster and web graphics
20 jpg
20 jpeg
20 png
20 gif
20 webp
20 avif
20 heic
20 heif

# Layered design, publishing, and high-dynamic-range images
25 psd
25 psb
25 xcf
25 kra
25 tif
25 tiff
25 exr
25 hdr
25 pdf
25 ai
25 eps

# Camera RAW formats
25 dng
25 cr2
25 cr3
25 nef
25 arw
25 raf
25 orf
25 rw2

# Native and proprietary CAD / 3D project formats
20 dwg
20 dgn
20 3dm
20 skp
20 fcstd
20 blend
20 3mf
20 sldprt
20 sldasm
20 catpart
20 catproduct
20 ipt
20 iam
20 prt
20 x_t
20 x_b
20 jt

# CAD and mesh interchange formats
25 dxf
25 step
25 stp
25 iges
25 igs
25 stl
25 obj
25 ply
25 ifc
)LVC";

inline constexpr size_t DEFAULT_HYBRID_STORAGE_LENGTH = sizeof(DEFAULT_HYBRID_STORAGE) - 1;