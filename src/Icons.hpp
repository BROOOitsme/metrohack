#pragma once

/// Keeps the icons and colours chosen with Unlock Icons. The game checks them while it reads its save, before any
/// normal mod runs, and swaps the locked ones for the first icon. So they are remembered here and put back.
namespace metro::icons {

void remember();
void putBack();

} // namespace metro::icons
