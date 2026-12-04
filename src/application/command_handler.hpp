#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace chat {

using CommandHandler = std::function<std::string(const std::vector<std::string_view>&)>;

} // namespace chat