# MetroHack

A free, open-source mod menu for Geometry Dash 2.2091 (Windows, and Linux through Proton),
built on [Geode](https://geode-sdk.org).

**Status: early.** The core logic is tested, and the mod compiles and loads in the game.
Scripted runs in the real game have checked the menu, mouse, click blocking, replay, FPS limit, editor
tools, cheat indicator, safe mode, trajectory, hitboxes, triggers, StartPos, practice coins, random seed,
platformer mode, chests, locked rooms, hitbox size, no collision, ice, shipcopter, coin pickup, physics TPS,
pause buffering, practice restarts and completions, accurate save, music sync, camera, coin shower,
shakes, wave trail, uncompleting levels, wave and swing in platformer levels, frame extrapolation, jumpscare, longer editor
levels, replay conversion, copying, verifying and editing levels, shops and locked rooms, checkpoints above 500,
music from memory, and the AutoDeafen+ row. The other hacks have not been checked in play yet.

## Use
Press **Tab** to open the menu. Hover a greyed-out row to see why it cannot be used. Click a hack to switch it on. A corner
triangle means it has settings: click the triangle to open them. Drag a tab by its header, click the
minus to collapse it, and use **Sort Interface** to put everything back. Start typing to search.

Mega Hack also opens with Tab, and two menus changing speed or noclip at once will conflict.
Disable other mod menus in Geode while using MetroHack.

Cheated attempts are not saved unless you turn off **Cheat Safety > Auto Safe Mode**.

### Cheat indicator
A dot in the corner is green for a clean attempt and red once a cheat was used. It stays red until the next
attempt, even if you switch the cheat off. With [Eclipse Menu](https://eclipse.menu) installed, your cheats
appear in its indicator instead. MetroHack also reports to indicators built on
[Cheat API](https://github.com/legowiifun/GeometryDashCheatAPI). Eclipse also opens with Tab by default, so give one of the menus another key.

## Test the core
Needs only CMake, Ninja and a C++23 compiler:

```bash
cmake -S . -B build-tests -G Ninja -DMETROHACK_TESTS_ONLY=ON
cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
```

## Build the mod
Install the [Geode CLI and SDK](https://docs.geode-sdk.org/getting-started/), then run `geode build`.
On Linux, `geode sdk install-linux` adds the cross-compiler files first.

This code was largely AI-written. The Geode Index rejects such mods, so share the built `.geode` file directly.

## Website and installer
`site/` is the website and `installer/` the Windows installer, which has the built mod inside.

```
cmake -S installer -B build/installer -DMETROHACK_MOD=build/metrohack.menu.geode
cmake --build build/installer
python3 tools/make_site.py
```

This puts the finished website in `build/site`: drag that folder into Cloudflare Pages, or start the
"Website" workflow for GitHub Pages. Once the website has an address, write it in `site/address.txt` and
rebuild. The mod and the installer then check there for new versions; while the file is empty, neither goes online.
To release a version, raise `version` in `mod.json`, rebuild and upload.

## Add a feature
1. Add an entry in `core/Catalog.cpp`. If it could help beat a level, tag it `Cheat`.
2. Read it in `src/` with `feature("tab.name")`.
3. Run the tests. They fail if either half is missing or an id is misspelled.

## Licence and credits
MetroHack is free and open source. Its licence has not been chosen yet. Work by others that it includes is listed with
its terms in `resources/THIRD-PARTY.txt`, which must stay inside the mod.

Menu font: [Inter](https://rsms.me/inter/), SIL Open Font License 1.1 (`resources/Inter-LICENSE.txt`).
The jumpscare picture and sound were made for MetroHack.
MetroHack is not affiliated with Mega Hack or RobTop Games.
