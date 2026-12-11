# GTA IV Slow-Mo

![GTA IV Slow-Mo](images/header.jpg)

Two slow-motion mods for the PC version of **GTA IV: The Complete Edition**:

- **Bullet Time**: switch slow motion on and off whenever you like, with Caps Lock or by clicking the right stick.
- **Max Payne 3 Kill Cam**: when your gun first hits someone, there's a chance the view cuts to a cinematic slow-motion camera. While it runs, you keep shooting and steer the camera and the speed with the controller.

They are separate downloads. Use one or both. Neither one changes any of the game's own files.

![Features](images/features.jpg)

## Requirements

| Mod | Needs |
|---|---|
| Bullet Time | An ASI loader. [FusionFix](https://github.com/ThirteenAG/GTAIV.EFLC.FusionFix) includes one. |
| Max Payne 3 Kill Cam | [CLEO Redux](https://re.cleo.li) installed for GTA IV |

Tested on the Steam Complete Edition (1.2.0.59) with FusionFix and an Xbox controller. Other versions are untested.

## Installing

### Bullet Time

1. Download **[GTAIV-BulletTime_v1.3.zip](https://github.com/HerbalZebra/GTAIV-BulletTime-KillCam/raw/main/download/GTAIV-BulletTime_v1.3.zip)**.
2. Extract the `plugins` folder into the game's `GTAIV` folder, next to `GTAIV.exe`. You should end up with `GTAIV\plugins\GTAIV.BulletTime.asi` and `GTAIV.BulletTime.ini`.

To uninstall, delete `GTAIV.BulletTime.asi`, `GTAIV.BulletTime.ini` and `GTAIV.BulletTime.log` from `plugins`.

### Max Payne 3 Kill Cam

1. Download **[GTAIV-MaxPayneKillCam_v1.0.zip](https://github.com/HerbalZebra/GTAIV-BulletTime-KillCam/raw/main/download/GTAIV-MaxPayneKillCam_v1.0.zip)**.
2. Extract the `plugins` folder into the game's `GTAIV` folder. You should end up with `GTAIV\plugins\CLEO\MaxPayneKillCam[mem][dll].js`.
3. Keep `[mem][dll]` in the file name. It lets CLEO Redux read the Xbox controller.

To uninstall, delete `MaxPayneKillCam[mem][dll].js` from `plugins\CLEO`.

## Controls

### Bullet Time

| Input | Action |
|---|---|
| Caps Lock / R3 | Switch bullet time on or off |

Settings are in `GTAIV.BulletTime.ini`:

- `Mode = 1`: slow motion stays on until you switch it off. `Mode = 2`: when switched on, slow motion only kicks in while you aim or shoot.
- `SlowMoScale` sets the game speed (0.30 = 30%). `RampInSeconds` and `RampOutSeconds` set how smoothly it changes.
- The keyboard key, controller button and an optional hold-to-slow key can all be changed.

Bullet time pauses itself during cutscenes, fades and minigames, and when you die or get busted.

### Max Payne 3 Kill Cam

| Controller | Keyboard and mouse | Action |
|---|---|---|
| RT | Left mouse | Keep shooting the body |
| Right stick up / down (hold) | | Faster / slower; let go to return to normal slow motion |
| Left stick | | Swing the camera around the target, raise or lower it |
| B | Backspace | Exit the cam |

- The cam starts on your first gun hit on someone, with a 1 in 4 chance.
- Shots during the cam are real: Niko fires his gun and uses his ammo.
- The target stays standing for a few shots and staggers before going down.
- You can't be hurt while the cam is running.

All settings are in the `CFG` block at the top of the script: chance, speeds, camera distance and height, stagger shots and more. Set `testMode: true` to see what the script is doing in `plugins\cleo_redux.log`.

## Using both together

Both mods control the game speed. Keep bullet time switched off while you use the kill cam, or they will fight over it.

## How they work

- **Bullet Time** is a small 32-bit DLL (`.asi`) loaded by the ASI loader. It calls the game's own script functions to change the time scale, and reads the keyboard and the Xbox controller. It has no network code. The only file it writes is `GTAIV.BulletTime.log`, a short troubleshooting log.
- **The kill cam** is a plain JavaScript file run by CLEO Redux, so you can read every line of it. It uses the game's script commands for the camera, time scale and shooting. On version 1.2.0.59 it reads the game's list of nearby people from memory so it can tell who you hit. It checks the list is valid first, and falls back to a slower search on other versions.

Some antivirus programs flag `.asi` files because they are DLLs loaded into a game. That is how most game fixes work.

## Building Bullet Time

You need clang, lld and the LLVM tools. On Linux or WSL (Ubuntu/Debian):

```
sudo apt install clang lld llvm
sh src/build.sh
```

The output is `src/GTAIV.BulletTime.asi`. It needs no C runtime and only imports from `kernel32.dll` and `user32.dll`.

The kill cam needs no building. CLEO Redux runs the `.js` file as it is.

## Repository layout

- `download/` - ready-to-use zips for players
- `plugins/` - the mod files in the same layout as the game folder
- `src/` - Bullet Time source (one C++ file), import lists and build script
- `images/` - artwork for this page

## Credits

Grand Theft Auto IV is by Rockstar Games. This is an unofficial fan mod, not connected with Rockstar Games or Take-Two Interactive, and it contains no game files. Story Mode / single player only. Made with AI assistance (Claude).

## Changelog

- **Bullet Time v1.3** - First public release. Toggle mode, R3 controller toggle.
- **Max Payne 3 Kill Cam v1.0** - First public release.
