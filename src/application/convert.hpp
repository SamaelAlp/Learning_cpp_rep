#pragma once

#include <charconv>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace chat {

struct RoomName { std::string value; };

template <typename T>
T convert(std::string_view sv) {
    using Decayed = std::decay_t<T>;
    
    if constexpr (std::is_same_v<Decayed, std::string_view>) {
        return sv;
    } else if constexpr (std::is_same_v<Decayed, std::string>) {
        return std::string(sv);
    } else if constexpr (std::is_same_v<Decayed, RoomName>) {
        if (sv.empty() || sv[0] != '#') {
            throw std::invalid_argument("Room name must start with '#'");
        }
        return RoomName{std::string(sv.substr(1))};
    } else if constexpr (std::is_arithmetic_v<Decayed>) {
        Decayed value{};
        auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
        if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
            throw std::invalid_argument("Invalid arithmetic value");
        }
        return value;
    } else {
        static_assert(sizeof(T) == 0, "Unsupported type for convert");
        return T{};
    }
}

}