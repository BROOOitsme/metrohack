#pragma once

#include <string_view>

namespace metro {

/// The French description of a feature, by its ID. Names stay in English. Empty if there is none.
std::string_view frenchDescription(std::string_view id);

} // namespace metro
