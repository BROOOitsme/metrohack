#pragma once

#include <string>
#include <string_view>

namespace metro {

/// The game writes positions with six digits. This puts the exact ones into an
/// object's saved text ("1,ID,2,X,3,Y,..."). Text in another shape is returned as it is.
std::string withExactPosition(std::string_view object, float x, float y);

} // namespace metro
