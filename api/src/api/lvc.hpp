#pragma once

// MODIFIABLE
#define PREALLOCATE_SMALL 10 // minimize vector allocations
#define PREALLOCATE       30

// DO NOT TOUCH

#include <stddef.h>
#include <stdint.h>
#define LVC_BOOL int8_t

#ifdef _WIN32
#define LVC_WINDOWS
#elif defined(__GNUC__) || defined(__clang__)
#define LVC_LINUX
#endif

#if defined(LVC_STATIC)
#define LVC_API
#elif defined(LVC_WINDOWS)
#if defined(LVC_MAKE_DLL)
#define LVC_API __declspec(dllexport) lvc
#else
#define LVC_API __declspec(dllimport)
#endif
#elif defined(LVC_LINUX)
#define LVC_API __attribute__((visibility("default")))
#else
#define LVC_API
#endif

#ifdef __cplusplus
#define LVC_NOEXCEPT noexcept
extern "C" {
#else
#define LVC_NOEXCEPT
#endif
typedef enum { DISTRIBUTED = 1, HYBRID = 2, CENTRALIZED = 3 } StorageBehaviour;

typedef struct {
    LVC_BOOL         local;
    StorageBehaviour storage_behaviour;
    const char*      location;
    const char*      server_link;
    const char*      repository_name;
    const char*      branch_name;
    const char*      clone_repository;
    LVC_BOOL         clone_versioning;
} LvcCreateInput;

typedef struct {
    char** paths;
    size_t len;
    size_t alloc;
} LvcConflictArray;

typedef struct LvcVersion LvcVersion;

typedef struct {
    char        id[65];
    char*       desc;
    LvcVersion* nested;
} LvcVersionEntry;

struct LvcVersion {
    size_t           len;
    size_t           alloc;
    char*            branch;
    LvcVersionEntry* entry;
};

typedef struct {
    char** branches;
    char*  name;
    size_t branches_len;
    size_t branches_alloc;
} LvcCategory;

typedef struct {
    LvcCategory* category;
    size_t       len;
} LvcCategoryList;

#define LVC_CATEGORY_UNCATEGORIZED "uncategorized"

LVC_API void   lvc_create(LvcCreateInput input, char** error_message) LVC_NOEXCEPT;
LVC_API char*  lvc_current(const char* lvc, char** error_message) LVC_NOEXCEPT;
LVC_API void   lvc_branch(const char* lvc, const char* branch_name, LVC_BOOL clean, char** error_message) LVC_NOEXCEPT;
LVC_API void   lvc_change_category(const char* lvc, const char* branch_name, const char* category_name, char** error_message) LVC_NOEXCEPT;
LVC_API void   lvc_goto(const char* lvc, const char* branch_name, char** error_message) LVC_NOEXCEPT;
LVC_API void   lvc_default(const char* lvc, const char* branch_name, char** error_message) LVC_NOEXCEPT;
LVC_API char** lvc_checkout(const char* lvc, char** error_message) LVC_NOEXCEPT;
LVC_API void   lvc_version(const char* lvc, int argc, char* argv[], const char* author, char** error_message) LVC_NOEXCEPT;
LVC_API LvcCategoryList*  lvc_category_list(const char* lvc, char** error_message) LVC_NOEXCEPT;
LVC_API void              lvc_category_list_free(LvcCategoryList* list) LVC_NOEXCEPT;
LVC_API LvcVersion*       lvc_history(const char* lvc, const char* branch, char** error_message) LVC_NOEXCEPT;
LVC_API void              lvc_history_free(LvcVersion* version) LVC_NOEXCEPT;
LVC_API void              lvc_terminal_conflict_solver(const char* lvc, char** error_message) LVC_NOEXCEPT;
LVC_API void              lvc_diff(const char* lvc, int argc, char* argv[], char** error_message) LVC_NOEXCEPT;
LVC_API LvcConflictArray* lvc_merge(const char* lvc, const char* src_branch_name, const char* src_lvc, char** error_message) LVC_NOEXCEPT;
LVC_API void     lvc_revert(const char* lvc, char* version_id, size_t input_count, char** input, char** error_message) LVC_NOEXCEPT;
LVC_API LVC_BOOL lvc_version_exists(const char* lvc, const char* id, char** error_message) LVC_NOEXCEPT;
LVC_API LVC_BOOL lvc_branch_exists(const char* lvc, const char* name, char** error_message) LVC_NOEXCEPT;
LVC_API void     lvc_free_charpp(char** arr) LVC_NOEXCEPT;
LVC_API void     lvc_run_tests(char** error_message) LVC_NOEXCEPT;
#ifdef __cplusplus
}
#endif

// defines which line of deflated version has what content
#define VERSION_PATTERN     0
#define VERSION_ROOT_TREE   1
#define VERSION_MESSAGE     2
#define VERSION_AUTHOR      3
#define VERSION_BRANCH      4
#define VERSION_BRANCH_FROM 5
#define VERSION_BRANCH_TO   6

// type string defines
#define TYPE_VERSION         "version"
#define TYPE_TREE            "tree"
#define TYPE_BLOB            "blob"
#define TYPE_PREPARE         "prepare"
#define TYPE_BRANCH          "branch"
#define TREE_CACHE_SEPARATOR "4"

// blob cache entries
#define CACHE_MTIME_SEC 0
#define CACHE_CTIME_SEC 1
#define CACHE_INO       2
#define CACHE_DEV       3
#define CACHE_UID       4
#define CACHE_GID       5
#define CACHE_MODE      6
#define CACHE_SIZE      7

// prefixes

#define PREFIX_DELETED "%DELETED% "