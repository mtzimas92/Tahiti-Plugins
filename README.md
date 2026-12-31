# Tbue plugin for Jarvis

A plugin for the Marvel Heroes Omega client (1.52.0.1700, 64-bit). It is loaded by [Jarvis](https://github.com/Crypto137/Jarvis) 1.1.0 or newer.

## What it adds

- Loot filter (`/lootfilter`)
- DPS meter (`/dps`, or the DPS METER bar at the top left)
- Buff icons (`/buffs`)
- Costume closet (`/closet`, needs server support)
- Craft several at once (needs server support)
- Favorite heroes in the roster
- Unassign button for the current team-up in the roster (needs server support)
- Stash search
- Command list (F6) and paste in chat (Ctrl+V)
- Movable panels and UI scale (`/ui`), mouse cursor size (`/cursor`)
- Health numbers on the target and boss bar
- Five difficulty buttons on the map (needs server support)
- Power tooltips that include the server's damage tuning
- Fixes for resource bars and cooldowns that got stuck after a refused power
- Fewer short freezes: no forced garbage collection each time a map cell unloads, and Direct3D on DXVK (needs `d3d9_dxvk.dll`, see below)
- A check for unknown files loaded into the game, and crash reports

## Install

1. Close the game.
2. Download the zip from Releases and unzip it into your Marvel Heroes folder (the one with `Data` and `UnrealEngine3`).
3. Start the game with the Bifrost launcher.

Settings, logs and crash reports are saved in `UnrealEngine3\Binaries\Win64\Plugins\Tahiti`.

## Performance fixes

Both are on by default. `Plugins\Tahiti\performance.txt` has a line for each (`SkipStreamingGC=1`, `UseDXVK=1`); set it to `0` to switch one off. A change takes effect the next time the game starts. `tbue_plugin.log` says what is on, and why something is off.

DXVK runs Direct3D 9 on Vulkan. The plugin uses it only when `d3d9_dxvk.dll` is next to the game exe (`UnrealEngine3\Binaries\Win64`), and only this exact file: the 64-bit `d3d9.dll` of [DXVK](https://github.com/doitsujin/dxvk) 3.1.1, renamed. Without the file, without a Vulkan driver, or when another `d3d9.dll` (ReShade, dgVoodoo) is already next to the game, the game uses Windows Direct3D as before.

## Build

Needs Visual Studio with the C++ tools (CMake and Ninja are included). Run `build.bat`. The result is `out\TbuePlugin.dll`.

| Folder | Content |
|---|---|
| `src` | The plugin |
| `data` | Lists built into the plugin (powers, items, costumes, buffs) |
| `tools` | Scripts that make those lists |
| `screens` | Script that adds our controls to five of the game's screens |
| `release` | Script that makes the player zip |

The game's own screen files are not in this repository. To run `screens/make.py`, extract `characterSheet`, `craftingPanel`, `partyHudPanel`, `rosterPanel` and `stashPanel` from `MarvelHUD_SF.upk` into `screens/stock`.

## Credits

- [Jarvis](https://github.com/Crypto137/Jarvis) by Crypto137 (MIT). `src/PluginApi.h` is from Jarvis.
- The movable panels, loot filter, DPS meter and performance fixes started from the [MHO Master Patch](https://github.com/Mekanation/mhomasterpatcher) by Mekanation, used with permission.

- [DXVK](https://github.com/doitsujin/dxvk) (zlib license) is not part of this repository. The player zip includes its unchanged `d3d9.dll`.

## License

GPL-3.0, see `LICENSE`. `src/PluginApi.h` is from Jarvis and is under the MIT license.
