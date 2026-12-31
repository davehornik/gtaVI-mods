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

In the VISE menu, under Extensions & Custom Menus -> G-Force Camera:

- **Braking, Acceleration, Corners**: how far the camera moves at most, each in centimetres.
- **Smoothness**: lower is quicker, higher is slower and softer.
- **In First Person, In Third Person**: turn it on or off for each view.
- **Third Person Strength**: the camera is farther away there, so it moves twice as much by default.
- **Presets**: Gentle, Realistic (the default) and Strong.

The same settings are in `bin/plugins/GForceCamera.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- Only the picture moves. The game's own camera stays where it is, so aiming and the right stick work as before.
- It lets go while you aim, in cinematic cameras, and in planes and helicopters.
- In third person the camera can reach into a wall for a moment when you are right in front of one.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.
- Since 1.0.1 it should also find the game on Tequila. I test only on larp-more-better, so please report how it goes.

## Uninstall

Delete `GForceCamera.asi` and `GForceCamera.ini` from `bin/plugins`.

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
