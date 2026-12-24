#pragma once

#include <string>
#include <vector>

namespace metro {

/// One thing in a row of the menu.
struct Cell {
    enum class Kind {
        Item,    ///< a feature ("level.noclip") or one of its options ("level.noclip/p1")
        Group,   ///< a name of its own; clicking it opens a popup with `more`
        Missing, ///< a Mega Hack entry MetroHack does not have; `note` says why
        Search, PickKey, PickHack, ViewKeys, RemoveKeys, Sort, ///< widgets of the menu itself
    };
    Kind kind = Kind::Item;
    std::string ref;               ///< for Item
    std::string label;             ///< for Group and Missing
    std::string note;              ///< for Missing
    std::vector<std::string> more; ///< extra features and options for the popup
    bool centered = false;
    bool leftAligned = false;      ///< actions are centred unless this is set
    bool corner = false;           ///< shows the settings corner even when there is only a key to set
};

struct MenuRow {
    std::vector<Cell> cells; ///< one, or two side by side
};

struct MenuTab {
    std::string name;
    int column = 0;
    bool scrolls = false; ///< takes the height that is left and scrolls inside
    std::vector<MenuRow> rows;
};

/// The whole menu: every tab, row by row, in the places Mega Hack v9.3.3 has them.
std::vector<MenuTab> const& menuLayout();

} // namespace metro
