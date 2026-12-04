#include <helper.hpp>

void insert_pattern(std::string& dest, const std::string& type, const char* category) {
    std::string header = type;
    header += ' ';
    header += std::to_string(dest.size());
    header += ' ';
    if (category != nullptr && type == TYPE_BRANCH)
        header += category;
    header += '\n';

    dest.insert(0, header);
}