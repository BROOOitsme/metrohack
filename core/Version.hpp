#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace metro {

/// "1.2.3" or "v1.2.3" as numbers; nothing if it is anything else.
inline std::optional<std::array<int, 3>> parseVersion(std::string_view text) {
    if (text.starts_with('v')) text.remove_prefix(1);
    std::array<int, 3> out{};
    for (int part = 0; part < 3; ++part) {
        size_t digits = 0;
        while (digits < text.size() && text[digits] >= '0' && text[digits] <= '9') {
            if (digits == 6) return {};
            out[part] = out[part] * 10 + (text[digits++] - '0');
        }
        if (!digits) return {};
        text.remove_prefix(digits);
        if (part == 2) break;
        if (!text.starts_with('.')) return {};
        text.remove_prefix(1);
    }
    if (!text.empty()) return {};
    return out;
}

/// Whether `offered` is a later version than `current`. Never true for nonsense.
inline bool isNewer(std::string_view offered, std::string_view current) {
    auto const a = parseVersion(offered), b = parseVersion(current);
    return a && b && *a > *b;
}

} // namespace metro
