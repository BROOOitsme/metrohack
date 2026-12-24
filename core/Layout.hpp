#pragma once

#include <string>
#include <vector>

namespace metro {

/// One tab window. Positions are in unscaled units.
struct TabWindow {
    std::string id;
    int column = 0;
    float x = 0, y = 0;
    float height = 0;       ///< measured by the UI each frame
    float fullHeight = 0;   ///< the same when not collapsed
    bool scrolls = false;   ///< fills the height that is left, so it never decides the menu's size
    bool collapsed = false; ///< only the header shows
    bool moved = false;     ///< dragged by the user, so no longer placed automatically
};

/// Tabs sit in columns. Tabs that share a column stack, and close up when one
/// above them is collapsed. A dragged tab stays where it was dropped.
struct TabLayout {
    std::vector<TabWindow> tabs;

    void arrange(float tabWidth, float gap);
    void reset();
    float width(float tabWidth, float gap) const; ///< of all columns
    /// Of the tallest column with every tab open and in place, so the menu keeps
    /// its size when a tab is collapsed or dragged away.
    float height(float gap) const;
};

} // namespace metro
