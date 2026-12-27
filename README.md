# Radio Volume for GTA IV

Changes the volume of the car radio in GTA IV with two keys while you drive: + makes it louder and - makes it quieter. The radios of other cars do not change.

My other add-ons are for GTA San Andreas. They are in [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play that game.

## What you need

- GTA IV Complete Edition **1.2.0.59**. With another version, the add-on does nothing.
- An [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), for example the one of [Fusion Fix](https://fusionfix.io).
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), to build the add-on. There is no finished file to download yet.

## Install

1. Install everything under "What you need".
2. Download this repository and build the add-on, see [Build and tests](#build-and-tests). You get the file `AppRecipes.RadioVolume.asi`.
3. Close the game. Copy `AppRecipes.RadioVolume.asi` and `AppRecipes.RadioVolume.ini` into the folder from which your [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) loads, for example `plugins`.
4. Start the game. Then open `AppRecipes.RadioVolume.log`, which is in the same folder. The line `On, at +6.0 dB.` means that the add-on works.

To remove the add-on, delete these files.

I normally install my whole game with [App Recipes](https://github.com/Jorl17/app-recipes), my personal installer. You do not need it here.

## Settings

The settings are in `AppRecipes.RadioVolume.ini`:

- `ChangeDb`: the change of the volume, from -12 to 12 dB. 0 is the volume of the original game, and the add-on comes with 6. The keys change this value by 2 dB and save it.
- `LouderKey` and `QuieterKey`: Windows virtual-key codes, normally 187 (+) and 189 (-). The + and - of the number pad always work too.
- `Enabled`: 0 turns the add-on off.

## How it works

The game sets the volume of the sound category `FRONTEND_RADIO` in every frame. This is the radio that you hear inside the car. We take over this one call and add our change to the volume. The music slider and the fades of the game for dialogue and menus are already part of that volume, so they work as before. The radios of other cars are in another category.

### Offsets in GTAIV.exe 1.2.0.59

Windows loads the game at a different address each time, so the offsets count from the start of the loaded file:

| Address | Name in the source | What it is |
|---|---|---|
| `0x4C3824` | `RADIO_CODE` | loads the category, just before the call |
| `0x4C3835` | `RADIO_CALL` | the call that we take over |
| `0x8D53A0` | `SET_CATEGORY_VOLUME` | audCategory::SetVolume(float), thiscall |
| `0xD62540` | `FRONTEND_RADIO_POINTER` | the pointer to the category |

## Build and tests

Put the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) in `PATH` and run this in a shell such as [Git Bash](https://git-scm.com/downloads):

    i686-w64-mingw32-clang -O2 -Wall -Wextra -shared -static -s -o AppRecipes.RadioVolume.asi radio_volume.c

The test runs the radio code of your own `GTAIV.exe` with the add-on, without starting the game. This script builds the add-on and the test, and runs them in an output folder:

    sh test/run.sh <bin folder of llvm-mingw> <GTAIV.exe> <output folder>

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA IV belongs to Rockstar Games. This project has no connection to them.
