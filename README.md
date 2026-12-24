<div align="center">

<img src="site/img/logo.svg" width="140" alt="MetroHack logo">

# MetroHack

**A free alternative to clients such as MegaHack.**

An open-source mod menu for Geometry Dash 2.2091, with noclip, hitboxes, a speedhack, replays, StartPos tools and more.

<a href="https://metrohack.pages.dev"><img src=".github/download.svg" width="260" alt="Download here"></a>

[Website](https://metrohack.pages.dev) · [GitHub](https://github.com/BROOOitsme/metrohack) · [Contact](mailto:metrohack.contact@gmail.com) · [Install](#install) · [FAQ](#faq) · [Build it yourself](#build-the-mod)

<img src="site/img/menu.webp" width="800" alt="The MetroHack menu open in Geometry Dash">

</div>

## What it does
- **Level:** noclip, show hitboxes, show trajectory, practice music, smart StartPos, auto deafen, click between frames, frame stepper, jump hack
- **Speedhack:** slow the game down or speed it up, with or without the music
- **Replays:** record a run, play it back, save and load it
- **Display:** FPS unlock, physics TPS and frame extrapolation
- **Status:** cheat indicator, FPS, CPS, percentage, attempts, noclip accuracy and more, on screen while you play
- **Cosmetic:** no shake, no particles, no glow, solid wave trail, icon randomiser, and an icon menu with its own icon and colours for every gamemode
- **Bypass:** unlock icons, main levels, shops and vaults
- **Creator:** copy hack, verify hack, longer levels, free scroll and custom object bypass

| Show Hitboxes | Show Trajectory |
| --- | --- |
| ![Red outlines around everything that kills you](site/img/hitboxes.webp) | ![Two curves showing where the cube will go](site/img/trajectory.webp) |

## Install
You need Geometry Dash 2.2091 and [Geode](https://geode-sdk.org/install), the free mod loader. Install Geode, open the
game once, then close it.

**With the app (Windows):** get the installer from [metrohack.pages.dev](https://metrohack.pages.dev), open it and click
Install. To update later, open it again. Windows may show "Windows protected your PC", because the app isn't signed:
choose **More info**, then **Run anyway**, or install by hand instead.

**By hand:** download the `.geode` file from [the website](https://metrohack.pages.dev) and put it in the `geode/mods`
folder inside your Geometry Dash folder. Don't unzip it.

**Linux:** install by hand, and set this in Steam under the game's Properties, Launch options:

```
WINEDLLOVERRIDES="xinput1_4=n,b" %command%
```

**macOS:** only through the Windows version of the game, and not tested yet. [The website has the steps](https://metrohack.pages.dev/#install).

Then start the game and press **Tab**.

## FAQ
**Is it really free?** Yes, all of it.

**Is this a crack of Mega Hack?** No. It has none of Mega Hack's code, and it doesn't unlock or include Mega Hack. Only
the menu's layout is similar.

**Is it safe?** It never reads your account or password. It only goes online to ask the website if there's a new version,
and you can switch that off in the menu. The code is all here to check.

**Will cheats count on my levels?** Not by default. If you use a cheat, that attempt's progress isn't saved. If you send
records to a list, check its rules first.

**Why isn't it on Geode's own list?** Geode doesn't take mods that were largely written by AI, and this one was. You still
need Geode to run it.

**Something doesn't work?** [Open an issue](https://github.com/BROOOitsme/metrohack/issues) or write to [metrohack.contact@gmail.com](mailto:metrohack.contact@gmail.com), and say
what you did and what happened.

## Using the menu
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

## Status
MetroHack is still early. The core logic is tested, and the mod compiles and loads in the game.
Scripted runs in the real game have checked the menu, mouse, click blocking, replay, FPS limit, editor
tools, cheat indicator, safe mode, trajectory, hitboxes, triggers, StartPos, practice coins, random seed,
platformer mode, chests, locked rooms, hitbox size, no collision, ice, shipcopter, coin pickup, physics TPS,
pause buffering, practice restarts and completions, accurate save, music sync, camera, coin shower,
shakes, wave trail, uncompleting levels, wave and swing in platformer levels, frame extrapolation, jumpscare, longer editor
levels, replay conversion, copying, verifying and editing levels, shops and locked rooms, checkpoints above 500,
music from memory, and the AutoDeafen+ row. The other hacks have not been checked in play yet.

## Test the core
Needs only CMake, Ninja and a C++23 compiler:

```bash
cmake -S . -B build-tests -G Ninja -DMETROHACK_TESTS_ONLY=ON
cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
```

## Build the mod
Install the [Geode CLI and SDK](https://docs.geode-sdk.org/getting-started/), then run `geode build`.
On Linux, `geode sdk install-linux` adds the cross-compiler files first.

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
