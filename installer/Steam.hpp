#pragma once

// Reading Steam's own files to find where a game is installed. No Windows code
// in here, so the core tests cover it.

#include <string>
#include <string_view>
#include <vector>

namespace metro::steam {

/// Every value stored under `key` in a Steam text file (.vdf or .acf), in order.
inline std::vector<std::string> values(std::string_view text, std::string_view key) {
    std::vector<std::string> found;
    std::string name; // the last string that could be a key
    bool haveName = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char const c = text[i];
        if (c == '{' || c == '}') haveName = false;
        if (c != '"') continue;
        std::string word;
        for (++i; i < text.size() && text[i] != '"'; ++i) {
            if (text[i] == '\\' && i + 1 < text.size()) ++i;
            word += text[i];
        }
        if (i >= text.size()) break; // cut off in the middle of a string
        if (haveName) {
            if (name == key) found.push_back(word);
            haveName = false;
        } else {
            name = std::move(word);
            haveName = true;
        }
    }
    return found;
}

/// The folders Steam keeps games in, from steamapps/libraryfolders.vdf.
inline std::vector<std::string> libraries(std::string_view libraryFolders) { return values(libraryFolders, "path"); }

/// The game's folder name inside steamapps/common, from its appmanifest. Empty
/// if the file does not say, or names somewhere outside that folder.
inline std::string installFolder(std::string_view manifest) {
    auto const found = values(manifest, "installdir");
    if (found.empty() || found[0] == "." || found[0] == ".." || found[0].find_first_of("/\\:") != std::string::npos) return {};
    return found[0];
}

} // namespace metro::steam
