#include "core/LevelText.hpp"

#include <charconv>
#include <cmath>

namespace metro {

namespace {

/// The shortest text that reads back as the same number, never with an exponent.
std::string exact(float value) {
    char text[64];
    auto const end = std::to_chars(text, text + sizeof text, value, std::chars_format::fixed).ptr;
    return {text, end};
}

} // namespace

std::string withExactPosition(std::string_view object, float x, float y) {
    std::string const original(object);
    if (!object.starts_with("1,") || !std::isfinite(x) || !std::isfinite(y)) return original;
    auto const idEnd = object.find(',', 2);
    if (idEnd == object.npos || object.substr(idEnd, 3) != ",2,") return original;
    auto const xEnd = object.find(',', idEnd + 3);
    if (xEnd == object.npos || object.substr(xEnd, 3) != ",3,") return original;
    auto const yEnd = object.find_first_of(",;", xEnd + 3);
    return std::string(object.substr(0, idEnd)) + ",2," + exact(x) + ",3," + exact(y) +
        std::string(yEnd == object.npos ? std::string_view() : object.substr(yEnd));
}

} // namespace metro
