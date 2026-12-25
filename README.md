![PilotAssist](PilotAssist/pictures/header-950x150.jpg)

# PilotAssist for C&C Generals Zero Hour

**One attack order, many targets.** You have 8 King Raptors with 48 missiles. You order an attack, and all of them fire at the same tank. PilotAssist fixes that: select your jets, press K, mark the targets and press Enter. Every target gets the number of missiles that destroys it, and all planes attack at the same time.

**[Download PilotAssist-0.1-Setup.zip](../../releases/latest)**

> This is version 0.1, an early version that is still in development. Feedback is welcome: open an [issue](../../issues) or write to cheburashka7498@gmail.com.

![All targets marked](PilotAssist/pictures/3-all-targets-marked.jpg)
![Missiles away](PilotAssist/pictures/4-missiles-away.jpg)

## Features

- One attack order for up to 64 targets
- Works out the missiles for each target, including upgrades and veteran units
- Works with all jets: King Raptors, Raptors, Stealth Fighters, Auroras and MiGs. Not for helicopters
- Its own button, icon and panel, in the style of the game

## Install

1. Download `PilotAssist-0.1-Setup.zip`, unpack it and start `PilotAssist-0.1-Setup.exe`.
2. It finds your Zero Hour folder, or you choose it. Click **Install**.
3. Start the game with the desktop shortcut **Generals - PilotAssist**.

You need your own copy of Zero Hour (tested with the Steam version on Windows 11). No file of your game is changed. To remove PilotAssist, start the setup again and click **Remove**. Windows may warn about an unknown publisher, because this is a small fan project without a paid signature.

## How to use it

Select jets of one type and press **K**, or click the PilotAssist button.

| Key | What it does |
| --- | --- |
| Click, drag a box, double-click | Mark one target, every enemy in the box, or every enemy of that type on screen |
| U / I / B | Mark all vehicles and aircraft / all infantry / all buildings on screen |
| 0-9 | Set the missiles for the target under the mouse |
| Enter | Launch |
| Esc | Cancel |

## Good to know

- Made for skirmish and solo play. Do not use it online against players who have the normal game: the game would go out of sync.
- Do not save in the middle of a PilotAssist attack: the planes forget the targets that are left.
- It has not been tested with GenLauncher or together with other mods.

## Source code and licence

This is a modified version of [GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) by TheSuperHackers (commit 30b07f5), which is based on the source code that Electronic Arts released. What was changed and how to build it is in [PILOTASSIST-CHANGES.md](PILOTASSIST-CHANGES.md). The original start page is [README-GeneralsGameCode.md](README-GeneralsGameCode.md). The automatic build files of the original project (`.github`) are left out here.

PilotAssist is free software under the GNU GPL version 3 or later, with the additional terms of Electronic Arts, see [LICENSE.md](LICENSE.md). Please do not send problems with PilotAssist to TheSuperHackers.

EA has not endorsed and does not support this product. Command & Conquer, Generals and Zero Hour are trademarks of Electronic Arts.
