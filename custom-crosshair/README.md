# Custom Crosshair

![Custom Crosshair](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/custom-crosshair/images/cover.jpg)

Your own crosshair instead of the game's. Pick the shape, the colour and the size, and see it right in the pause menu.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer

## Install

1. Close the game.
2. Copy the folder `plugins` into `LarpMoreBetter/bin`.
3. Start the game and aim.

## Settings

In the game: Esc -> VISE Plugins -> madPsyko's Mods, the tab **Crosshair**. The page needs a recent VISE, I use 1.2.6. The same settings are in the VISE menu, under Extensions & Custom Menus -> Custom Crosshair.

- **Shape**: Cross, Cross + dot, T, Circle, Circle + dot, Dot.
- **Colour**: White, Green, Cyan, Vice Pink, Yellow, Orange, Red, Black.
- **Size, Gap, Thickness**: how large it is, and the free space in the middle.
- **Outline**: a dark edge, so you see it on a bright background. 0 is none.
- **Opacity**: how solid it is.

![The six shapes](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/custom-crosshair/images/1-shapes.png)

All of it is also in `bin/plugins/CustomCrosshair.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- The crosshair is fixed. It does not open up when you move or shoot, as the game's own does.
- It does not turn red on an enemy, and it has no hit marker.
- It shows when the game would show its crosshair, and is gone when the game hides it.
- Turn the mod off and the game's crosshair is back at once. Only the picture changes, not how you aim.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.

## Compatibility

Made and tested on larp-more-better with VISE 1.2.6 and game build 1.0.2.1. Other launchers, such as Tequila and VODKA, may work too, but I don't have them here to test.

If something goes wrong, please open an [issue](https://github.com/davehornik/gtaVI-mods/issues/new/choose) and write:

- your launcher and its version, and the version of VISE
- what you did, what happened and what should have happened
- the lines with `CustomCrosshair` from `vise.log` (on larp-more-better it is in `bin`). Look for your user name in them and remove it.

## New versions

Once per start of the game the mod asks GitHub for [one small file](https://github.com/davehornik/gtaVI-mods/blob/main/versions.json) with the newest versions of my mods. If there is a newer one, you get one message on the phone in the game. Nothing is downloaded or installed, and the mod sends nothing about you or your game. As with every web page, GitHub sees your IP address.

To turn it off, switch off **Update notifications** in the tab Updates. To turn it off before the first start, make the file `madPsykoMods.ini` next to the mod with these two lines:

```ini
[Updates]
notify=0
```

If you have more of my mods, only one of them asks, and the setting is shared.

## Uninstall

Delete `CustomCrosshair.asi` and `CustomCrosshair.ini` from `bin/plugins`, and `madPsykoMods.ini` if you have no other mod of mine.

## Credits

- Mod by davehornik
- The VISE project by letilav0 described how the game's HUD decides what to show (MIT, see `licenses/VISE.txt`)

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

With [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
cd custom-crosshair
ZIG=/path/to/zig.exe sh build.sh
cd build && ./test_plugin.exe && ./test_plugin.exe native
cd ../.. && python pack.py custom-crosshair         # makes custom-crosshair/dist/CustomCrosshair-<version>.zip
```

## Licence

MIT, see `LICENSE`.
