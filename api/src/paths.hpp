#pragma once

#include <filesystem>
#include <helper.hpp>
#include <lvc.hpp>
#include <random>
#include <unistd.h>
#include <unordered_map>
#include <vector>

using TreeMap = std::unordered_map<std::string, Lines>;

inline constexpr std::string foldername_branch   = "branch";
inline constexpr std::string foldername_category = "category";
inline constexpr std::string foldername_local    = "local";
inline constexpr std::string foldername_object   = "object";
inline constexpr std::string foldername_tmp      = "tmp";
inline constexpr std::string foldername_cache    = "cache";
inline constexpr std::string filename_default    = "default";
inline constexpr std::string filename_current    = "current";
inline constexpr std::string filename_prepare    = "prepare";
inline constexpr std::string filename_name       = "name";
inline constexpr std::string filename_ignore     = "lvc.ignore";
inline constexpr std::string filename_storage    = "lvc.storage";
inline constexpr std::string filename_tmp        = "tmp";
inline constexpr std::string filename_merge      = "merge";
inline constexpr std::string filename_conflict   = "conflict";
inline constexpr std::string postfix_tree_cache  = "TREE_CACHE";

enum class PendingType : uint8_t {
    remove,
    remove_conditional_exists,
    remove_conditional_empty,
    remove_all,
    create_directory,
    create_directory_conditional,
    create_directories,
    create_directories_conditional,
    rename
};

struct Pending {
    PendingType           type;
    std::filesystem::path src;
    std::filesystem::path dest;
};

class Paths {
    char**               error_message;
    std::vector<Pending> pending;
    size_t               tmp_counter = 0;

    void handle_pending(const Pending& pending);

  public:
    const std::filesystem::path lvc;
    const std::filesystem::path root;
    const std::filesystem::path object;
    const std::filesystem::path branch;
    const std::filesystem::path category;
    const std::filesystem::path current;
    const std::filesystem::path storage;
    const std::filesystem::path ignore;
    const std::filesystem::path local;
    const std::filesystem::path name;
    const std::filesystem::path cache;
    const std::filesystem::path tmp;

    Paths(const char* lvc_c_str, bool preallocate, char** error_message);
    ~Paths();
    void                               move_pending(const Pending& entry);
    std::filesystem::path              get_tmp_file();
    std::vector<std::filesystem::path> resolve(
        const Lines& inputs, const std::string& version_id, const std::string& tree_id, const TreeMap& tree_map, bool prefix_deleted,
        bool include_folders, bool only_changed);
};