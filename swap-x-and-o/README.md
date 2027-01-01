# Swap X and O

![Swap X and O](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/swap-x-and-o/images/cover.jpg)

O confirms and X cancels in menus, as on the older Japanese PlayStations. The button pictures in the menus change with it.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer
- A controller. On an Xbox pad it swaps A and B.

## Install

1. Close the game.
2. Copy the folder `plugins` into `LarpMoreBetter/bin`.
3. Start the game and open the pause menu: O confirms, X goes back.

## Settings

In the game: Esc -> VISE Plugins -> madPsyko's Mods, the tab **Swap X/O**. The page needs a recent VISE, I use 1.2.6. The same settings are in the VISE menu, under Extensions & Custom Menus -> Swap X and O.

- **Swap X and O**: turns the mod on or off.
- **Also in shops and on screens in the world**: turn this off if a button does the wrong thing while you play.

All of it is also in `bin/plugins/SwapXO.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- It works in the pause menu, on the map, on the phone and in shops. Driving, shooting and the rest of the game stay as they are.
- Both the button and its picture are swapped.
- Turn the mod off and everything is back at once.
- I tested it with a DualSense. An Xbox pad should work the same, but I have not tried one.
- Menus that other mods draw by themselves may keep X to confirm.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.

## Compatibility

Made and tested on larp-more-better with VISE 1.2.6 and game build 1.0.2.1. Other launchers, such as Tequila and VODKA, may work too, but I don't have them here to test.

If something goes wrong, please open an [issue](https://github.com/davehornik/gtaVI-mods/issues/new/choose) and write:

- your launcher and its version, and the version of VISE
- what you did, what happened and what should have happened
- the lines with `SwapXO` from `vise.log` (on larp-more-better it is in `bin`). Look for your user name in them and remove it.

## New versions

Once per start of the game the mod asks GitHub for [one small file](https://github.com/davehornik/gtaVI-mods/blob/main/versions.json) with the newest versions of my mods. If there is a newer one, you get one message on the phone in the game. Nothing is downloaded or installed, and the mod sends nothing about you or your game. As with every web page, GitHub sees your IP address.

To turn it off, switch off **Update notifications** in the tab Updates. To turn it off before the first start, make the file `madPsykoMods.ini` next to the mod with these two lines:

```ini
[Updates]
notify=0
```

If you have more of my mods, only one of them asks, and the setting is shared.

## Uninstall

Delete `SwapXO.asi` and `SwapXO.ini` from `bin/plugins`, and `madPsykoMods.ini` if you have no other mod of mine.

## Credits

- Mod by davehornik
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

With [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
cd swap-x-and-o
ZIG=/path/to/zig.exe sh build.sh
cd build && ./test_plugin.exe && ./test_plugin.exe native
cd ../.. && python pack.py swap-x-and-o         # makes swap-x-and-o/dist/SwapXO-<version>.zip
```

## Licence

MIT, see `LICENSE`.
