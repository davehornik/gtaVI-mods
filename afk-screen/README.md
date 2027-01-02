# AFK Screen

![AFK Screen](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/afk-screen/images/cover.jpg)

Leave the controller alone for a while and a neon sign lights up with what you have been doing in Leonida. Touch anything and it is gone.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer

## Install

1. Close the game.
2. Copy the folders `scripts` and `plugins` into `LarpMoreBetter/bin`.
3. Start the game. The settings are in the VISE menu, under Extensions & Custom Menus -> AFK Screen.

To update, copy the new files over the old ones. Your settings stay.

## What it shows

The pages take turns every 10 seconds:

- **This session**: time played, distance, money made, vehicles stolen, kills, longest chase, top speed and more. Six lines at most; what has not happened yet is left out.
- **Jason & Lucia**: the whole story, from the game's own statistics, with their relationship.
- **As Jason / As Lucia**: the one you are playing, with their Criminal Profile and favorite ride.
- **New milestone**: comes first when you pass a round number, such as 300 stolen vehicles or 100 hours. It waits until you have seen it.

The sign over them is a different one every time.

## When it comes up

After 45 seconds without input, or together with the game's own idle camera. You can set 15 seconds to 15 minutes. **The game is not paused**, so leave your character somewhere safe.

"Show Now" in the menu shows it right away: close the menu and let go of the controller.

**Potato Mode** in the menu turns the neon glow off, so there is less to draw. Try it if your FPS drops while the screen is up.

## Good to know

- It only reads the game's statistics. Your save is not changed.
- The mod's own texts are in English.
- The game hides its HUD only while its idle or cinematic camera runs. Otherwise the HUD stays and the screen moves above the minimap.
- "This session" starts counting about half a minute after a save is loaded.

## Uninstall

Delete `plugins/AFKScreenMenu.asi`, `scripts/afk_screen.luau`, `scripts/lib/afk_screen_look.luau` and the folder `scripts/afk_screen`. The settings are in `scripts/.data/afk_screen.json`.

## Credits

- Mod by davehornik
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)
- Fonts based on Pacifico, Saira and Sofia Sans (SIL Open Font License, texts in `scripts/afk_screen/fonts`). They were cut down, given other line heights and renamed.
- Rage Italic (International Typeface Corporation) and Pricedown (Typodermic Fonts) belong to their owners and are not under the licence of this mod. Without them, in `scripts/afk_screen/own`, the mod uses the free fonts.

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

The script needs no building. The menu page is a small plugin in `plugin/`, built with [Zig](https://ziglang.org) 0.17.1 in Git Bash:

```sh
cd afk-screen
ZIG=/path/to/zig.exe sh plugin/build.sh          # builds and tests the plugin
RUNNER=/path/to/vise-mod-test.exe sh test.sh     # tests the script, needs the VISE Developer SDK
cd .. && python pack.py afk-screen              # makes afk-screen/dist/AFK-Screen-<version>.zip
```

## Licence

MIT, see `LICENSE`. The fonts are not part of it, see Credits.
