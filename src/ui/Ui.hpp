#pragma once

#include <string>

struct ImFont;

namespace metro::ui {

void setup(std::string const& regularFont, std::string const& boldFont);
void drawMenu();
void drawStatus();
ImFont* statusFont(bool bold);
std::string const& searchText();

} // namespace metro::ui
