#pragma once
#include <string_view>
#include <cstring>
#include <meta>


namespace DBTags {

struct ExcludeFromTable {};
static constexpr ExcludeFromTable skipMem;

struct TableTag {};
struct ColumnTag {};

template <typename Tag>
struct Name {
    const char* name;

    consteval Name(std::string_view s): name(std::define_static_string(s)) {}

    constexpr bool operator==(const Name& other){
        return std::strcmp(name, other.name) == 0;
    }

};

using Table = Name<TableTag>;
using Column = Name<ColumnTag>;

}