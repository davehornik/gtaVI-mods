# RadioHaptics

![RadioHaptics](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/radio-haptics/images/cover.jpg)

Feel the car radio. The bass of whatever is playing goes into the haptics of your DualSense.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer
- A DualSense controller, over USB or Bluetooth

## Install

1. Close the game.
2. Copy the folder `plugins` into `LarpMoreBetter/bin`.
3. Start the game, get into a car and turn the radio on.

## Settings

In the game: Esc -> VISE Plugins -> madPsyko's Mods, the tab **Radio**. The page needs a recent VISE, I use 1.2.6. The same settings are in the VISE menu, under Extensions & Custom Menus -> Radio Haptics.

- **Strength**: how strong the music is in your hands.
- **Punch**: 0 is all of the bass evenly, 200 only the hits.
- **From, To**: the band of sound you feel, in Hz. A higher To gives you more than the bass.
- **Lift Deep Bass To**: the pad is weak at the deepest notes. With this they are felt at the frequency you choose, as strong as they are in the song. 0 is off, 30 Hz is the lowest, try 50 to 60. It changes only the vibrations, not the sound.
- **Step Back For The Game**: how much the music steps back while the game itself shakes the pad.

All of it is also in `bin/plugins/RadioHaptics.ini`. The file is made on the first start, and changes are read while the game runs.

## Good to know

- Works with all of the game's stations, and with GTA VI Spotify Radio. That mod is not needed.
- It only does something in game build 1.0.2.1. In any other build it leaves the game alone.
- Nothing is felt while the radio of your own car is off, even when a car next to you plays music.
- Do not use "Reload Eligible Plugins" in VISE while Spotify Radio is installed: song names disappear until a restart. That is not caused by this mod.

## Compatibility

Made and tested on larp-more-better with VISE 1.2.6 and game build 1.0.2.1. Other launchers, such as Tequila and VODKA, may work too, but I don't have them here to test.

If something goes wrong, please open an [issue](https://github.com/davehornik/gtaVI-mods/issues/new/choose) and write:

- your launcher and its version, and the version of VISE
- what you did, what happened and what should have happened
- the lines with `RadioHaptics` from `vise.log` (on larp-more-better it is in `bin`). Look for your user name in them and remove it.

## New versions

Once per start of the game the mod asks GitHub for [one small file](https://github.com/davehornik/gtaVI-mods/blob/main/versions.json) with the newest versions of my mods. If there is a newer one, you get one message on the phone in the game. Nothing is downloaded or installed, and the mod sends nothing about you or your game. As with every web page, GitHub sees your IP address.

To turn it off, switch off **Update notifications** in the tab Updates. To turn it off before the first start, make the file `madPsykoMods.ini` next to the mod with these two lines:

```ini
[Updates]
notify=0
```

If you have more of my mods, only one of them asks, and the setting is shared.

## Uninstall

Delete `RadioHaptics.asi` and `RadioHaptics.ini` from `bin/plugins`, and `madPsykoMods.ini` if you have no other mod of mine.

## Credits

- Mod by davehornik
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

With [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
cd radio-haptics
ZIG=/path/to/zig.exe sh build.sh
python make_test_sound.py                        # a plain beat for the test
cd build && ./test_dsp.exe ../test/radio.f32 && ./test_menu.exe && rm -f RadioHaptics.ini && ./test_plugin.exe ./RadioHaptics.asi ../test/radio.f32
cd ../.. && python pack.py radio-haptics         # makes radio-haptics/dist/RadioHaptics-<version>.zip
```

## Licence

MIT, see `LICENSE`.
