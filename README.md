# Vanilla Conquer
Vanilla Conquer is a fully portable version of the first generation C&C engine and is capable of running both Tiberian Dawn and Red Alert on multiple platforms. It can also be used for mod development for the Remastered Collection.

The main focus of Vanilla Conquer is to keep the default out-of-box experience faithful to what the games were back when they were released and work as a drop-in replacement for the original executables while also providing bug fixes, compatiblity and quality of life improvements.

Current project goals are tracked as [GitHub issues with the goal label](https://github.com/Vanilla-Conquer/Vanilla-Conquer/issues?q=is%3Aissue+is%3Aopen+label%3Agoal).

## Chat with us

There are rooms on multiple platforms for discussion:

- [The Assembly Armada](https://discord.gg/UnWK2Tw) on [Discord](https://discord.gg)
- [#vanilla-conquer:vi.fi](https://matrix.to/#/#vanilla-conquer:vi.fi) on [Matrix](https://matrix.org)
- [#vanilla-conquer](https://web.libera.chat/?channel=#vanilla-conquer) on [Libera.Chat](https://libera.chat]) IRC network

All of these rooms are bridged together so people can choose their preferred service. Please be nice to each other.

## Building

We support wide variety of compilers and platforms to target. Vanilla Conquer is known to compile with recent enough gcc, MSVC, mingw-w64 or clang and known to run on Windows, Linux, macOS and BSDs.

### Getting the source

SDL3 is included as a git submodule, so clone with `--recurse-submodules` or run this in an existing clone:

```sh
git submodule update --init
```

### Presets

A [CMakePresets.json](CMakePresets.json) file is provided that contains presets for common build configurations and is used by our CI scripts to build the release builds. These presets require the [Ninja](https://ninja-build.org/) build tool to be available in the system PATH in order to be used.

The `vanillara-debug` preset is for development on Windows. It uses Visual Studio instead of Ninja and builds only VanillaRA, as a 64-bit Debug build without optimizations:

```sh
cmake --preset vanillara-debug
cmake --build --preset vanillara-debug
```

We also provide an example [CMakeUserPresets.json](resources/CMakeUserPresets.json.example) that can be copied to the root source directory and renamed. You can edit this file to create your own development presets that won't be included in git commits. A few example presets are provided which override the release presets to build a "debug" configuration.

To build using a preset, add `--preset preset_name` to the CMake command line examples below.

### Windows

#### Requirements

The following components are needed to build Vanilla Conquer executables:

 - [MSVC v142 C++ x86/x64 build tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
 - Windows 10 SDK
 - CMake (installable from MSVC build tools)

#### Building

In a VS command line window in the Vanilla Conquer source directory:

```sh
cmake -B build .
cmake --build build
```

This will build Vanilla Conquer executables in the build directory. If you are building Remastered dlls you need to configure cmake with `-A win32` and ensure your VS command line is x86.

### Linux / macOS / BSD

#### Requirements

- GNU C++ Compiler (g++) or Clang
- CMake
- On Linux and BSD, the development files of the display and audio systems SDL3 should support

On Debian/Ubuntu you can install the build requirements as follows:

```sh
sudo apt update
sudo apt install g++ cmake pkg-config libasound2-dev libpulse-dev libpipewire-0.3-dev libx11-dev libxext-dev \
    libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev \
    libdecor-0-dev libdrm-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev libegl1-mesa-dev libdbus-1-dev libudev-dev
```

For other distributions see [the SDL3 documentation](thirdparty/SDL/docs/README-linux.md).

#### Building

```sh
cmake -B build .
cmake --build build
```

This will build Vanilla Conquer executables in the build directory.

### Other SDL versions and OpenAL

SDL3 is built from the `thirdparty/SDL` submodule and linked into the executables. To use an installed SDL3 instead, add `-DSDL3_SYSTEM=ON` and, if it isn't found, `-DCMAKE_PREFIX_PATH=/path/to/SDL3`.

SDL2 with OpenAL can still be used, which needs the development files of both:

```sh
cmake -DSDL3=OFF -DSDL2=ON -DSDL2_ROOT_DIR=/path/to/SDL2 -DOPENAL_ROOT=/path/to/OpenAL -B build .
```

There is also a `sdl2` preset. Use `-DSDL1=ON` in place of `-DSDL2=ON` for SDL1. On Windows copy `SDL2.dll` and `OpenAL32.dll` to your game directory, on macOS a portable bundle needs [macdylibbundler](https://github.com/auriamg/macdylibbundler) to add the libraries.

### Icons

CMake will attempt to generate icons in an appropriate format for Windows and macOS if ImageMagick is found in the system PATH. Otherwise you will end up with generic "program" icons.

## Releases

Binary releases of the latest commit are available from [here](https://github.com/TheAssemblyArmada/Vanilla-Conquer/releases/tag/latest), which is updated whenever new code is merged into the main branch.

## Running

### VanillaTD and VanillaRA

Copy the Vanilla executable (`vanillatd.exe` or `vanillara.exe`) to your legacy game directory, no other files are needed for SDL3 builds.

For Tiberian Dawn the final freeware Gold CD release ([GDI](https://www.moddb.com/games/cc-gold/downloads/command-conquer-gold-free-game-gdi-iso), [NOD](https://www.moddb.com/games/cc-gold/downloads/command-conquer-gold-free-game-nod-iso)) works fine.

For Red Alert the freeware [CD release](https://web.archive.org/web/20080901183216/http://www.ea.com/redalert/news-detail.jsp?id=62) works fine as well.
The official [Red Alert demo](https://www.moddb.com/games/cc-red-alert/downloads/command-conquer-red-alert-demo) is also fully playable.
The demo supports custom skirmish maps (except interior) and includes one campaign mission for both Allied and Soviet from the retail game.

While it is possible to use the game data from the Remastered Collection, The Ultimate Collection or The First Decade they are currently _not_ supported.
Any repackaged version that you may already have from any unofficial source is _not_ supported.
If you encounter a bug that may be data related like invisible things or crashing when using a certain unit please retest with the retail data first before submitting a bug report.

#### Higher resolutions in VanillaRA

`GameWidth` and `GameHeight` in the `[Video]` section of `redalert.ini` set the resolution the game itself runs at, so that more of the map is visible. The default is 640x400, and the largest is 3040x2880:

```ini
[Video]
GameWidth=1280
GameHeight=720
```

`Width`, `Height`, `WindowWidth` and `WindowHeight` still set the size this is scaled to. Menus, movies and score screens keep their original size in the middle of the screen.

`Scaler` in the same section sets how the picture is scaled to that size:

- `pixelart` (the default) is sharp and gives every pixel the same size, also when the scale is not a whole number. It needs an SDL3 build, others use `nearest` instead.
- `nearest` only repeats pixels, so at 2.7 times the size some are wider than others and letters look uneven.
- `linear` is smooth but blurry.

The game saves this setting, so a `redalert.ini` from an older version still has `Scaler=nearest`. Change or remove that line to get `pixelart`.

The sidebar gets more rows on a higher screen if the art for it is present, for example in the `EXPAND3.MIX` of the CnCNet version. Like that version, VanillaRA loads `EXPAND3.MIX` to `EXPAND9.MIX`, `MOVIES-1.MIX` to `MOVIES-10.MIX`, `MOVIES-TLF.MIX`, `CAMPAIGN.MIX`, `AFTERMATH.MIX` and `COUNTERSTRIKE.MIX` when they exist.

#### Extra theaters in VanillaRA

VanillaRA has the five extra theaters of the CnCNet patches, in the same order and with the same names and files: winter, desert, jungle, barren and cave. Their data files are `WINTER.MIX`, `DESERT.MIX`, `JUNGLE.MIX`, `BARREN.MIX` and `CAVE.MIX`. A map can use any theater that has its data file, and the game refuses a map when the file of its theater is missing. The original temperate, snow and interior theaters keep the original template and terrain filters, so a standard map behaves as before. A map that opts in to one of the extra theaters by naming it in its `[Map]` `Theater` entry can use every template and terrain object that has artwork for that theater.

#### Media files and options in VanillaRA

The following settings in the `[Options]` section of `redalert.ini` come from the CnCNet version. All files are optional and are only used when they exist.

- `UseSmallInfantry=yes` loads `SMALLINFANTRY.MIX`, which replaces the infantry artwork with smaller sprites.
- `UseBetaTeslaTank=yes`, `UseBetaDestroyer=yes`, `UseBetaCruiser=yes`, `UseBetaSubmarine=yes` and `UseBetaGunboat=yes` load `BETATESLATANK.MIX`, `BETADESTROYER.MIX`, `BETACRUISER.MIX`, `BETASUBMARINE.MIX` and `BETAGUNBOAT.MIX`, which replace the artwork of those units with their beta versions.
- `UseDOSInterfaceMod=yes` loads `DOSINTERFACEMOD.MIX`, which replaces parts of the interface with the DOS version.
- `PlayEnglishIntro=no` skips the startup movie, also when the game is not started with `-NOINTRO`.
- `ShowAllMusic` defaults to `no`, which only plays the songs of the side and the mission. `ShowAllMusic=yes` explicitly opts in to playing every available song, whatever the side or the mission. The menu and score screen music (`MAP`, `SCORE`, `INTRO` and `CREDITS`) is never part of the playlist.
- `GameLanguage` selects a language pack, which replaces the text of the game: 1 is no language pack (the default), 2 is `GERMANLANGUAGEPACK.MIX`, 3 is `GERMANCENSOREDLANGUAGEPACK.MIX`, 4 is `GERMANUNCENSOREDLANGUAGEPACK.MIX`, 5 is `FRENCHLANGUAGEPACK.MIX`, 6 is `SPANISHLANGUAGEPACK.MIX` and 7 is `RUSSIANLANGUAGEPACK.MIX`.

`MUSIC.INI` adds songs to the playlist, up to 100 tracks in total including the original themes; songs beyond that limit are ignored. It has the sections `[Filenames]`, `[Fullnames]` and `[Tracklength]`, with the same number for each song. The numbers are read in ascending order and gaps are allowed:

```ini
[Filenames]
1=MYSONG.AUD
2=OTHERSONG

[Fullnames]
1=My Song
2=Other Song

[Tracklength]
1=180
2=240
```

The file name is the name of the `.AUD` file, with or without the extension. An entry with an empty or missing file name is skipped. The full name is shown as the title; when it is missing or empty, the file name is used instead. The track length in seconds shows how long the song is; a missing, negative or too large value is treated as 0 (unknown). The songs come after the original ones, and every house can play them. A song that is missing from the game data is skipped. Reading `MUSIC.INI` again replaces the songs loaded earlier.

`OOS-FIX.MIX` is loaded and cached when it exists, as are `SPEECH.MIX` and `SCORES.MIX`, so that reading them during a game doesn't make it stutter. `SPAWN1.MIX` is only loaded when the game is started by a client with `-SPAWN`.

#### Classic ports

Which classic CnCNet and community patches are already present, implemented as opt-in options or still deferred, with their settings and limitations, is listed in [docs/classic-ports.md](docs/classic-ports.md).

#### Games with 16 players in VanillaRA

Skirmish and network games can have up to 16 players, including computer players. Everybody in a network game needs a version that supports this, also in games with fewer players. The Remastered build still has the limit of eight players.

- The new colors are white, black, flaming blue, bright green, magenta, bright yellow, navy and fire. White, black and flaming blue come from the [ra303p-iran](https://github.com/mvdhout1992/ra303p-iran) patch, and fire is based on a color of Nyerguds' Tiberian Dawn patches.
- Players start on waypoints 0 to 15 of the map. If a map has fewer start waypoints than players, the others start on random positions. A game with more than eight players only uses waypoints 8 to 15 that are on passable ground inside the map.
- Computer players only get the new colors in games with more than eight players.
- The radar shows eight names at a time. The map button goes to the next page.
- F1 to F8 and Shift+F1 to Shift+F8 send messages to the other players. See [Messages in network games of VanillaRA](#messages-in-network-games-of-vanillara).
- `Players` in the `[Maximums]` section of the rules has no effect.

#### Messages in network games of VanillaRA

| Key | Sends a message to |
| --- | --- |
| F1 to F7 | The first seven other players |
| F8 or Enter | Everybody |
| Shift+F1 to Shift+F8 | The other players 8 to 15 |
| Backspace | Your allies |

- The keys follow the order of the names on the radar, without you and the computer players. They stay the same during the whole game, also if a player leaves.
- While you type, Tab changes the recipient and Shift+Tab goes back. The order is everybody, your allies, and then the other players. The text that you typed stays.
- A message to your allies only goes to players who are also allied with you.
- The line has the color of the player who gets the message, and your own color if it goes to everybody or to your allies. It turns grey if the recipient is gone. The message can't be sent then, until you choose somebody else with Tab.
- Defeated players and spectators who see the whole map can only send messages to everybody.

#### Zooming in VanillaRA

The battlefield can be zoomed in to four times its normal size and out to a third of it. The sidebar, the radar, the tabs and the menus keep their size.

- The mouse wheel zooms while the mouse is over the battlefield, towards the point under the mouse. Over the sidebar it still scrolls the sidebar.
- `Page Up` zooms in and `Page Down` zooms out, like in the Remastered Collection.

Zooming out stops when the whole width or height of the map is visible, so a small map on a high resolution can't be zoomed out. The zoom is kept for the next mission, but not after the game is closed. It only changes what you see yourself, so players in a network game can each use their own zoom.

The keys are set like the other hotkeys, in the `[SDLHotkeys]` section of `redalert.ini` with their SDL scan codes, and `MouseWheelZoom=no` turns off zooming with the wheel:

```ini
[Mouse]
MouseWheelZoom=yes

[SDLHotkeys]
KeyZoomIn=75
KeyZoomOut=78
```

#### Hotkeys from Yuri's Revenge in VanillaRA

All keys of the original game stay the same. These are new:

| Key | Setting | Action |
| --- | --- | --- |
| W | `KeySelectType` | Select the units of the same type as the selected ones on the screen, and on the whole map if you press it again. Hold it while you click or drag to select all units of those types on the screen |
| V | `KeySelectCombatants` | Select your combat units on the screen, and on the whole map if you press it again |
| J | `KeyHealthNav` | Go through the critical, damaged and healthy units of the selection, or of the screen if nothing is selected |
| D | `KeyDeploy` | Deploy the selected units: MCVs, minelayers, loaded transports and so on |
| Ctrl+F | `KeyFollow` | Keep the view on the selected unit. Press it again or move the view to stop |
| M | `KeyRadarEvent` | Go to the last place where your base was attacked, a unit was lost or reinforcements arrived. Press it again quickly to go further back |
| Ctrl+Q | `KeyTabStructures` | Scroll the sidebar to the structures, and place one if it is ready |
| Ctrl+W | `KeyTabDefenses` | Scroll the sidebar to the defenses, and place one if it is ready |
| Ctrl+E | `KeyTabInfantry` | Scroll the sidebar to the infantry |
| Ctrl+R | `KeyTabUnits` | Scroll the sidebar to the vehicles, ships and aircraft |
| Ctrl+S | `KeyScreenshot` | Save a picture of the game as `screenshot-<date>-<time>.png` in the directory of the save games |
| Z | `KeyPlanningMode` | Waypoint mode, see below |
| C | `KeyCheer` | Let your infantry cheer |
| Ctrl+B | `KeyBeacon` | Place a beacon that your allies also see, in multiplayer games. You can have three |
| Delete | `KeyDeleteBeacon` | Delete the selected waypoint or beacon |
| None | `KeyCursorPosition` | Show the map cell under the mouse |

Shift+V and Shift+J add to the selection. Spectators and replay viewers can only use the follow, radar event, screenshot and cell keys.

In waypoint mode you give the selected units a route of up to 16 orders. Hold Z, click for each order, and release Z to start. Each waypoint shows a flag, and allies see it too. While you hold Z:

- Click the first or another waypoint of the route to make the units repeat it from there.
- Click a waypoint of another route to make the selected units follow that route.
- Click a waypoint with nothing selected to select it, and press Delete to remove it.

A normal order, stop or scatter ends the route. Aircraft and buildings can't have one. Routes and beacons are kept in saved games and replays.

All players in a multiplayer game need a version with these commands, and older versions can't play replays that use them.

The keys are set in the `[SDLHotkeys]` section of `redalert.ini`, with their SDL scan codes. Add 256 for Shift, 512 for Ctrl and 1024 for Alt. 0 turns a key off. A new key does nothing if you already use it for something else:

```ini
[SDLHotkeys]
KeyFollow=521
KeyCursorPosition=14
```

#### Replays in VanillaRA

Every campaign, skirmish and multiplayer game, whether it is started from the menu or by a client, is recorded to a `game-<date>-<time>.replay` file in the directory of the save games. To play one back, choose _Load Game/Replay_ in the main menu. Each mission or restart gets its own file, and a recording ends when a saved game is loaded.

A bar at the bottom of the map controls the playback. Click or drag its track to go to any moment, forward or back. The keys are:

| Key | Action |
| --- | --- |
| `Space` | Pause or continue, and start over at the end |
| `-` and `=` | Play slower or faster, from 1/4x to 8x |
| `,` and `.` | Go 15 seconds back or forward. `.` plays a single frame while paused |
| `Home` and `End` | Go to the start or the end |
| `T` | Show or hide the money, kills, units and buildings of each player |
| `H` | Show or hide the bar |

A `.replay` file is an ordinary, compressed zip archive. Rename it to `.zip` to open it in a program that goes by the extension. It has these files:

| File | Contents |
| --- | --- |
| The map, such as `scm01ea.ini` | Playing back uses this copy, so you don't need the map yourself |
| `spawn.ini` | Only if a client started the game, see below. The IP addresses of the other players are replaced by `0.0.0.0` |
| `spawn.xdp` and `spawnam.xdp` | The rules, if the client supplied them |
| `replay.bin` | The recorded game, with the CRC-32 checksums of the map and `spawn.ini` |

The game checks all the checksums, and doesn't play back a replay in which something was changed. If your own rules differ from those of the replay, the game warns that it may not play back correctly.

The replay is compressed when the game ends. If the game crashes, the replay isn't a complete archive, but the game can still play it back.

Replays only work with the version of the game that recorded them. To turn off recording, set `AutoSaveReplays` in `redalert.ini`:

```ini
[Options]
AutoSaveReplays=no
```

#### Comparing replay checksums of two builds in VanillaRA

`tools/compare-port-replays.py` runs two builds of `vanillara.exe` with the same fixed-seed offline `-SPAWN` skirmish and compares the simulation CRC of every frame in their recordings. Run it with Python 3 and a test data directory that has a map and a `spawn.ini`, for example `E:/ra-test-input-guide`:

```sh
python tools/compare-port-replays.py BUILD_A/vanillara.exe BUILD_B/vanillara.exe --data-dir E:/ra-test-input-guide
```

Each game runs in its own fresh temporary directory containing a copy of the test data directory and the executable. The temporary `REDALERT.INI` points the game's data and user paths at that directory, so the original build, data and user directories are not changed. Both games are started with `-MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST -SPAWN -XX` and are stopped after 30 seconds at most (`--seconds` can lower this limit). The tool refuses a `spawn.ini` with extra players or without a fixed `Seed`. It reads `RECORD.BIN` even when the game was stopped before it finished the zip archive, skips the header, scenario state and spawn metadata, and compares only the frame numbers and per-frame CRCs. It fails with exit code 1 on a CRC mismatch, an assertion, a launch error or a replay without frames. `--keep` keeps the temporary directories for inspection.

#### Saved skirmish games in VanillaRA

A skirmish can be saved, loaded and deleted in the options menu like a mission, and quick save and quick load work too. The list shows `(Skirmish)` before its name.

#### House colors and countries in VanillaRA

The section of a house in a map can give it another color, and let it act like another country:

```ini
[Greece]
Color=3
Country=USSR
```

`Color`, or `Colour` like in the CnCNet version, is the number of a color from 0 to 15. `Country` is the name or the number of a house. In a multiplayer game this only works for the houses of the map, as the players choose their own.

#### Crash reports in VanillaRA

If the game crashes on Windows, it shows the address of the crash and saves a `ra95crash-<address>.dmp` file in the directory of the save games. Please add that file to a bug report. To save all memory of the game too, in `ra95crash_memory.dmp`, use this setting. That file is several hundred megabytes, and is replaced by the next crash:

```ini
[Options]
GenerateMemoryDump=yes
```

#### Soylent Green in VanillaRA

The Soylent Green cheat of the PlayStation version turns ore into civilians, which scream when a harvester collects them. Right click these sidebar buttons in order during a game: Repair, Sell, Map, Map, Sell, Repair. They stand in for the X, O, triangle, triangle, O, X of the PlayStation. A beep confirms the code, and entering it again turns the cheat off.

It only changes what you see and hear. Gems, the value of the ore and the radar stay the same, and it does not put network games or recordings out of sync.

### Starting Red Alert from a client

`vanillara.exe -SPAWN` starts the game that is described in `spawn.ini`, without showing the menu. The file has the format that the CnCNet 5 client writes. The game exits when the match is over.

- Skirmish games, network games with up to 16 players and computer players, and single player missions are supported, as are starting positions, handicaps, teams and spectators.
- The rules come from `spawn.xdp` and `spawnam.xdp` if those files exist, instead of `rules.ini` and `aftrmath.ini`.
- Network games connect directly, or through a CnCNet tunnel if the `[Tunnel]` section has an address. All players need this version of the game. It can't play together with the original game.
- Colors 8 to 15 are white, black, flaming blue, bright green, magenta, bright yellow, navy and fire. The sections for houses go up to `Multi16`, and alliances up to `HouseAllyFifteen`. Alliances use house numbers 12 to 27 for `Multi1` to `Multi16`.
- Maps can give objects, teams and triggers to whoever starts at a waypoint, see [docs/spawn-houses.md](docs/spawn-houses.md).
- The results of a multiplayer game are written to `stats.dmp`.
- Cooperative maps with `IsCoopMode=yes` are supported, see [docs/coop-mode.md](docs/coop-mode.md). Saved network games are not.
- `LoadSaveGame=yes` with `SaveGameNumber` continues a saved mission or skirmish.
- Spectators see what each player owns and killed in the sidebar, the money of the players in the radar, and the production and money of every building.
- The game is recorded as a replay, which can be played back from the menu without the client.

#### Running VanillaRA in the background

VanillaRA keeps running, with sound, when it is minimized or another window has the focus. This needs an SDL build.

Four command line switches let VanillaRA run without getting in the way, for example during automated testing:

- `-MINIMIZED` starts the game in a minimized window without taking the focus. It overrides fullscreen for that run without changing `redalert.ini`. It needs an SDL3 build.
- `-NOAUDIO` runs the game without sound and without opening an audio device.
- `-NOINTRO` skips the startup movie and goes straight to the main menu. On a first run, when `PlayIntro` in `redalert.ini` is not `no` yet, it also skips the automatic start of the first mission and leaves `PlayIntro` as it is. Mission movies still play.
- `-LOCALHOST` binds the network socket to `127.0.0.1`, so that Windows Firewall does not ask for permission. Network games then only work between copies of the game on the same computer, started with `-SPAWN` and without a tunnel.

```sh
vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST
```

### Remastered

The build process will produce _Vanilla_TD_ and _Vanilla_RA_ directories in your build directory if you enable them with `-DBUILD_REMASTERTD=ON` and `-DBUILD_REMASTERRA=ON`.
These work as mods for the Remastered Collection.

To manually install a local Remastered mod, launch both games once then head to _My Documents/CnCRemastered/CnCRemastered/Mods_.
You should see _Tiberian\_Dawn_ and _Red\_Alert_ directories.

#### Tiberian Dawn

Copy the _Vanilla_TD_ directory to the _Tiberian\_Dawn_ directory.

The directory structure should look like this:

    My Documents/CnCRemastered/CnCRemastered/Mods/Tiberian_Dawn/Vanilla_TD/Data/TiberianDawn.dll
    My Documents/CnCRemastered/CnCRemastered/Mods/Tiberian_Dawn/Vanilla_TD/ccmod.json
    My Documents/CnCRemastered/CnCRemastered/Mods/Tiberian_Dawn/Vanilla_TD/GameConstants_Mod.xml

You should now see the new mod in the mods list of Tiberian Dawn Remastered.

#### Red Alert

Copy the _Vanilla_RA_ directory to the _Red\_Alert_ directory.

The directory structure should look like this:

    My Documents/CnCRemastered/CnCRemastered/Mods/Red_Alert/Vanilla_RA/Data/RedAlert.dll
    My Documents/CnCRemastered/CnCRemastered/Mods/Red_Alert/Vanilla_RA/ccmod.json

You should now see the new mod in the mods list of Red Alert Remastered.
