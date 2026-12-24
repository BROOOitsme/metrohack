#pragma once

namespace metro::screenshot {

void request();
/// Called twice a frame, before and after the menu is drawn; takes the picture
/// at whichever moment the settings ask for.
void capture(bool menuDrawn);
void openFolder();

} // namespace metro::screenshot
