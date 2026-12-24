#pragma once

#include <imgui.h>

// Proportions measured in a screenshot of Mega Hack v9.3.3: nine narrow columns,
// a header and rows of equal height, hairline gaps. Colours are ours.
namespace metro::ui::theme {

// The current theme's colours, set by apply().
inline ImU32 Panel, RowHover, Field, FieldHover, Text, TextMuted;
inline ImU32 Off; ///< bar and corner of a switched-off row

inline constexpr ImU32 Clean = IM_COL32(76, 201, 120, 255);
inline constexpr ImU32 Cheating = IM_COL32(235, 77, 75, 255);

/// `index` follows the choices of the Theme setting: Dark, Black, Light.
inline void apply(int index) {
    auto grey = [](int v) { return IM_COL32(v, v, v, 255); };
    static constexpr int shades[][7] = {
        {46, 58, 31, 38, 230, 150, 118},
        {8, 28, 20, 30, 230, 145, 95},
        {240, 224, 252, 255, 30, 105, 150},
    };
    auto const& s = shades[index >= 0 && index < 3 ? index : 0];
    Panel = grey(s[0]), RowHover = grey(s[1]), Field = grey(s[2]), FieldHover = grey(s[3]);
    Text = grey(s[4]), TextMuted = grey(s[5]), Off = grey(s[6]);
}

// Unscaled units; multiply by the interface scale.
inline constexpr float ReferenceHeight = 1080; ///< window height at which one unit is one pixel
inline constexpr float TabWidth = 195.5f, PopupWidth = 270, ScrollbarWidth = 9;
inline constexpr float Row = 23.5f, Gap = 4, Inset = 5;
inline constexpr float FontSize = 18, TitleSize = 19;

} // namespace metro::ui::theme
