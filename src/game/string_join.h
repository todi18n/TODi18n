// Join: several string pieces into one string with a single allocation (a chain of operator+ allocates a temporary per step).
#pragma once
#include <initializer_list>
#include <string>
#include <string_view>

namespace game {

inline std::string Join(std::initializer_list<std::string_view> parts) {
    size_t size = 0;
    for (const std::string_view part : parts) size += part.size();
    std::string out;
    out.reserve(size);
    for (const std::string_view part : parts) out.append(part);
    return out;
}

}  // namespace game
