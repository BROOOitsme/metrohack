#include "core/Layout.hpp"

#include <algorithm>

namespace metro {

void TabLayout::arrange(float tabWidth, float gap) {
    std::vector<float> nextY;
    for (auto& tab : tabs) {
        if (tab.moved) continue;
        if (nextY.size() <= size_t(tab.column)) nextY.resize(size_t(tab.column) + 1, gap);
        tab.x = gap + float(tab.column) * (tabWidth + gap);
        tab.y = nextY[size_t(tab.column)];
        nextY[size_t(tab.column)] += tab.height + gap;
    }
}

void TabLayout::reset() {
    for (auto& tab : tabs) tab.moved = tab.collapsed = false;
}

float TabLayout::width(float tabWidth, float gap) const {
    int columns = 0;
    for (auto const& tab : tabs) columns = std::max(columns, tab.column + 1);
    return gap + float(columns) * (tabWidth + gap);
}

float TabLayout::height(float gap) const {
    std::vector<float> columns;
    for (auto const& tab : tabs) {
        if (columns.size() <= size_t(tab.column)) columns.resize(size_t(tab.column) + 1, gap);
        if (!tab.scrolls) columns[size_t(tab.column)] += tab.fullHeight + gap;
    }
    return columns.empty() ? 0 : *std::ranges::max_element(columns);
}

} // namespace metro
