# Getaway Report

![Getaway Report](https://raw.githubusercontent.com/davehornik/gtaVI-mods/main/getaway-report/images/cover.jpg)

Lose the police, or don't: when the chase is over, a neon card tells you how it went.

## You need

- GTA VI 1.0.2.1 on larp-more-better
- VISE 1.2 or newer

## Install

1. Close the game.
2. Copy the folder `scripts` into `LarpMoreBetter/bin`.
3. Start the game. The settings are in the VISE menu, under Extensions & Custom Menus -> Getaway Report.

To update, copy the new files over the old ones. Your settings stay.

## What it shows

One of four signs, with a police light bar and the most stars you had:

- **Lost 'em**: you got away
- **Heat's off**: the stars went by themselves
- **Wasted** and **Busted**: you did not

Under it are up to four numbers. The length of the chase is always there, and at the end how you got away or the money you lost. In between are the shots you fired and the cops you killed, or, if there were none, the distance and your top speed.

## Settings

- **Getaway Report**: on or off
- **Kilometres**: off for miles
- **Stays For**: 5, 8, 12 or 20 seconds
- **Potato Mode**: no neon glow, so there is less to draw. Try it if your FPS drops while the card is up
- **Show Last Report**: close the menu and the card comes up again

## Good to know

- The card comes up about 3 seconds after the stars are gone. After "Wasted" it waits until you are back on your feet.
- Chases shorter than 10 seconds get no card. Pauses and cutscenes do not count into the time.
- Loading a save or switching the character during a chase ends the report without a card.
- It only reads the game. Your save is not changed.
- The mod's own texts are in English.

## Uninstall

Delete `scripts/getaway_report.luau`, `scripts/lib/getaway_report_look.luau` and the folder `scripts/getaway_report`. The settings are in `scripts/.data/getaway_report.json`.

## Credits

- Mod by davehornik
- VISE by letilav0 (MIT, see `licenses/VISE.txt`)
- Fonts based on Pacifico, Saira and Sofia Sans (SIL Open Font License, texts in `scripts/getaway_report/fonts`). They were cut down, given other line heights and renamed.
- Pricedown (Typodermic Fonts) and Rage Italic (International Typeface Corporation), which the pictures of the signs are made with, belong to their owners and are not under the licence of this mod. Without the folder `scripts/getaway_report/own` the mod uses the free fonts.

Unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.

## Build it yourself

The script needs no building. In Git Bash:

```sh
cd getaway-report
RUNNER=/path/to/vise-mod-test.exe sh test.sh     # tests the script, needs the VISE Developer SDK
cd .. && python pack.py getaway-report          # makes getaway-report/dist/Getaway-Report-<version>.zip
```

`make_images.py` draws the signs and the stars.

## Licence

MIT, see `LICENSE`. The fonts and the pictures in `own` are not part of it, see Credits.
