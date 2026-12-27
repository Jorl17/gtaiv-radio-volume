# Radio Volume for GTA IV

Change the volume of the car radio with two keys while you drive: + makes it louder and - quieter.

## What you need

- GTA IV Complete Edition **1.2.0.59**. Other versions have other addresses.
- An ASI loader, for example the one of [Fusion Fix](https://fusionfix.io).

## Install

1. Build the add-on, see "Build". There are no ready builds here yet.
2. Close the game and put `AppRecipes.RadioVolume.asi` and `AppRecipes.RadioVolume.ini` into the folder from which your ASI loader loads, for example `plugins`.
3. Start the game. To remove the add-on, delete the two files.

I install my own setup with [App Recipes](https://github.com/Jorl17/app-recipes), my personal tool that puts a whole modded game together from a recipe. You do not need it for this.

## How it works

Every frame, the game sets the volume of the sound category `FRONTEND_RADIO`. We take over that one call and add our own amount. The music slider of the game and its fades for dialogue work as before, and the radios of other cars do not change.

## Build

`i686-w64-mingw32-clang -O2 -Wall -Wextra -shared -static -s -o AppRecipes.RadioVolume.asi radio_volume.c`, with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw).

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA IV belongs to Rockstar Games.
