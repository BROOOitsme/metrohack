#pragma once

#include <string_view>

namespace metro {

/// The French description of a feature, by its ID. Names stay in English. Empty if there is none.
std::string_view frenchDescription(std::string_view id);

/// The French for a sentence of the menu itself, or the sentence as it is if there is none.
std::string_view inFrench(std::string_view english);

} // namespace metro
