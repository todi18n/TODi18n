# todi18n on Android: installation

The Android build is an **APK for 32-bit ARM (armeabi-v7a)**, made for Android TV boxes and projectors (tested: an XGIMI XK03H, Android 11)
with a **hardware keyboard**. It is sideloaded: it is not on Google Play. Background and status: [ANDROID-PORT.md](ANDROID-PORT.md).

Like every other version, todi18n **does not contain the game**. You need your own copy of the US release of *The Typing of the Dead*
(`Tod_e.exe` and its folders). It is only read, never modified.

## What you need

- An Android device, Android 7.0 (API 24) or newer, that runs 32-bit ARM apps, with OpenGL ES 2 and a USB or Bluetooth keyboard.
  Devices that only run 64-bit code (many recent phones) cannot install this APK.
- About 700 MB free on the device and a USB stick (FAT32 / exFAT) or free space on the device.
- Your US install of the game as a folder on a computer.

## 1. Put the game and the APK on a USB stick

Copy two things to the stick: `todi18n.apk` and your game folder (the folder that contains `Tod_e.exe`, `cam`, `coli`, `evt`, `mot`, `pol`,
`sound`, `tex`, `word`), named **`game`** or **`TOD`**. Nothing else has to be prepared: the app checks the files and generates the one extra file
it needs (`typing_reference.bank`) itself. The game files on the stick are only read, never modified. After the first start the stick is not needed
any more. (Instead of a stick the game folder can sit in a folder `TOD` or `game` in the device's shared storage.)

## 2. Install the APK

Plug the stick into the device and open `todi18n.apk` with a file manager (on Android TV the vendor's file manager, *Downloader* or *X-plore*);
allow installing from unknown sources if it asks. With adb instead: `adb install todi18n.apk`
(a new version over an old one: `adb install -r todi18n.apk`).

Every update must be signed with the same key as the installed version, otherwise Android refuses it and the app has to be uninstalled first
(that deletes the saves).

## 3. First start

Open **todi18n** from the TV home screen. At the first start it

1. asks for the storage permission (**Allow**): the game folder is read from the stick;
2. copies the files the game needs (about 590 MB, about a minute; the screen shows the progress) into its own folder on the device. Every file is
   checked against the list of the pristine US install while it is copied; a missing or changed file stops it and names the file;
3. generates `typing_reference.bank` from the copy (a few seconds).

The next starts go straight into the game. You can unplug the stick. If the game folder is not found at the first start (stick not plugged in, folder named differently), a message lists
every place that was searched. An interrupted first start continues with the files that are still missing.

- Saves and settings are kept in the app's own storage and survive updates.
- The **Keychron** key lights (a C3 Pro 8K on a USB port): Android shows a USB permission dialog once; accept it. See [KEYCHRON-LEDS.md](KEYCHRON-LEDS.md).
- Keys are read **by position**, typed as the chosen language's layout would be (German umlauts, the ISO key). Android's own keyboard layout
  setting plays no part.

## With adb

A game folder pushed to `/sdcard/Android/data/com.todi18n.app/files/game` (with the bank inside, `tools/setup_game_data.sh` makes one) is used
as it is, without the check:

    adb push game /sdcard/Android/data/com.todi18n.app/files/

## Known problems

- A tutorial can show a black screen after leaving a previous one with F10. F10 still returns to the menu.
- Escape sometimes does not reach the game.
- If the device is off or asleep, adb says "No route to host". Wake it and `adb connect` again.
- The TV screensaver moves the app to the background after a few idle minutes.
