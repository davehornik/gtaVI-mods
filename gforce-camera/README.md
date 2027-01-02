# G-Force Camera

![G-Force Camera](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/gforce-camera/images/cover.jpg)

Feel the weight of the car. The camera is thrown forward when you brake, pressed back when you accelerate and pushed to the outside of a corner.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer

## Install

1. Close the game.
2. Copy the folder `plugins` into `LarpMoreBetter/bin`.
3. Start the game, get into a car and brake hard.

## Settings

In the game: Esc -> VISE Plugins -> madPsyko's Mods, the tab **G-Force**. The page needs a recent VISE, I use 1.2.6. The same settings are in the VISE menu, under Extensions & Custom Menus -> G-Force Camera.

- **Braking, Acceleration, Corners**: how far the camera moves at most, each in centimetres. In first person it stops at 24 cm forward and 12 cm back, whatever you set, so that you don't end up in the seat.
- **Smoothness**: lower is quicker, higher is slower and softer.
- **In First Person, In Third Person**: turn it on or off for each view.
- **Third Person Strength**: the camera is farther away there, so it moves twice as much by default.
- **Feel**: Gentle, Realistic (the default) or Strong. It sets braking, acceleration, corners and smoothness at once. In the VISE menu these are the three presets.

All of it is also in `bin/plugins/GForceCamera.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- Only the picture moves. The game's own camera stays where it is, so aiming and the right stick work as before.
- It lets go while you aim, in cinematic cameras, and in planes and helicopters.
- In third person the camera can reach into a wall for a moment when you are right in front of one.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.

## Compatibility

Made and tested on larp-more-better with game build 1.0.2.1 and VISE 1.2.6, this version with VISE 1.3.0. A player reported that it works on Tequila too. I don't have that or other launchers, such as VODKA, here to test.

If something goes wrong, please open an [issue](https://github.com/davehornik/gtaVI-mods/issues/new/choose) and write:

- your launcher and its version, and the version of VISE
- what you did, what happened and what should have happened
- the lines with `GForceCamera` from `vise.log` (on larp-more-better it is in `bin`). Look for your user name in them and remove it.

## New versions

Once per start of the game the mod asks GitHub for [one small file](https://github.com/davehornik/gtaVI-mods/blob/main/versions.json) with the newest versions of my mods. If there is a newer one, you get one message on the phone in the game. Nothing is downloaded or installed, and the mod sends nothing about you or your game. As with every web page, GitHub sees your IP address.

To turn it off, switch off **Update notifications** in the tab Updates. To turn it off before the first start, make the file `madPsykoMods.ini` next to the mod with these two lines:

```ini
[Updates]
notify=0
```

If you have more of my mods, only one of them asks, and the setting is shared.

## Uninstall

Delete `GForceCamera.asi` and `GForceCamera.ini` from `bin/plugins`, and `madPsykoMods.ini` if you have no other mod of mine.

## Credits

- Mod by davehornik
- The way the picture is moved comes from DriveView by its contributors (MIT, see `licenses/DriveView-LICENSE.txt`)
- The idea and the feel come from the camera shift in Menyoo by joeplenty (MIT, see `licenses/Menyoo-LICENSE.txt`)
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

With [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
cd gforce-camera
ZIG=/path/to/zig.exe sh build.sh
cd build && ./test_motion.exe && ./test_plugin.exe && ./test_plugin.exe native
cd ../.. && python pack.py gforce-camera         # makes gforce-camera/dist/GForceCamera-<version>.zip
```

## Licence

MIT, see `LICENSE`.
