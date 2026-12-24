#include "core/Looks.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace metro::looks {

namespace {

std::uint8_t channel(double value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255)); }

Rgb between(Rgb a, Rgb b, double part) {
    auto mix = [part](int from, int to) { return static_cast<std::uint8_t>(std::lround(from + (to - from) * part)); };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

} // namespace

Rgb fromHue(double hue, double saturation, double value) {
    double const six = (hue - std::floor(hue)) * 6;
    auto part = [&](double shift) {
        double const k = std::fmod(shift + six, 6);
        return channel(value - value * saturation * std::clamp(std::min(k, 4 - k), 0.0, 1.0));
    };
    return {part(5), part(3), part(1)};
}

Rgb shade(Paint const& paint, double time) {
    double const turns = time / std::clamp(paint.seconds, Paint::MinSeconds, Paint::MaxSeconds);
    double const round = turns - std::floor(turns);
    switch (paint.kind) {
        case Paint::Kind::Rainbow: return fromHue(round);
        case Paint::Kind::Pastel: return fromHue(round, 0.6);
        case Paint::Kind::Fade2:
        case Paint::Kind::Fade3: {
            int const count = paint.kind == Paint::Kind::Fade2 ? 2 : 3;
            int const at = std::min(static_cast<int>(round * count), count - 1);
            return between(paint.colors[at], paint.colors[(at + 1) % count], round * count - at);
        }
        default: return paint.colors[0];
    }
}

std::span<Swatch const> swatches() {
    static std::vector<Swatch> const all = [] {
        constexpr int Rows[6][16] = {
            {51, 19, 48, 9, 62, 63, 10, 29, 70, 42, 11, 27, 72, 73, 0, 1},
            {37, 53, 54, 55, 26, 59, 60, 61, 71, 14, 31, 45, 105, 28, 32, 20},
            {25, 56, 57, 58, 30, 64, 65, 66, 46, 67, 68, 69, 2, 38, 79, 80},
            {74, 75, 44, 3, 83, 16, 4, 5, 52, 41, 6, 35, 98, 8, 36, 103},
            {40, 76, 77, 78, 22, 39, 84, 50, 47, 23, 92, 93, 7, 13, 24, 104},
            {33, 21, 81, 82, 34, 85, 86, 87, 49, 95, 96, 97, 43, 99, 100, 101},
        };
        std::vector<Swatch> made;
        for (int row = 0; row < 6; ++row) {
            for (int column = 0; column < 16; ++column) made.push_back({Rows[row][column], column, row});
        }
        int column = 4;
        for (int index : {106, 88, 89, 90}) made.push_back({index, column++, 6});
        column = 0;
        for (int index : {12, 91, 17, 102, 18, 94, 15}) made.push_back({index, column++, 7}); // white to black
        return made;
    }();
    return all;
}

} // namespace metro::looks
