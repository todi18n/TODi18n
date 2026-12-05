# Tutorial key highlights on a real keyboard (Keychron C3 Pro 8K)

The tutorial's laptop glows the keys to press: first both hands, then one hand, then the finger's group, then the group's keys go out
one by one until a single key is left. With a Keychron C3 Pro 8K (ISO) the same keys can glow on the real keyboard: red = glows,
white = off. This is optional. The game does not depend on it and works the same without the script, without the keyboard and without
the udev rule below.

## Typing rounds (Arcade, Original, VS CPU, Drill)

Outside the tutorial the keyboard guides the word its player is typing when the word is longer than 5 characters. That is player 1 as long as the Options > 2 Player
keyboard setup is not done (the keyboards cannot be told apart). Once it is done, it is the player the setup assigned the Keychron to
(recognised by "Keychron" in its OS name); if neither assigned keyboard is a Keychron, it is player 1 again. Drill words are player 1's. During a round all keys are white; the next key to type blinks
red/white and the key after it stays red. Typing advances the pair; when the last character is next, it blinks alone, and once typed all
keys are white again. With several words on screen the aimed word is known after its first typed character. The key is found through the
attached keyboard's layout. A character that needs Shift and is not a letter (`!`, `_`, `?` ...; letters ignore case) also lights the Shift key of the other hand, with the same blink as its key. Words with characters outside the ASCII range light nothing for those characters.
Outside a round (menus, pause) the keyboard shows its own colours. Code: `GameplayLitKeys` in `src/port/tools/play.cpp`.

## How it works

1. The port streams the glowing keys on a Unix socket when it is started with `HOTD2_LEDS=/path/to/socket`
   (`src/port/tools/led_sink.h`, `World::TutorialLitKeys`). One text line per change: `K <index>:<level> ...` while the tutorial
   keyboard runs, `-` when it does not. Indices are positions of the game's key table (US positions), so every language layout works.
2. `tools/keychron_leds.py` reads the stream and writes the colours of the keys to the keyboard over its Raw HID interface with
   Keychron's per-key colour command (`0xA8 0x0A`, 9 LEDs per packet; about 0.5 ms a packet). Only changed LEDs are sent.
3. The colours go to the keyboard's RAM only. The script never sends the save command. Whenever the tutorial stops, the game exits
   or the script ends, the colours the keyboard had are written back, and replugging the keyboard restores them anyway.

## Requirements

- Keychron C3 Pro 8K, ISO layout (USB `3434:0531`), wired, running Keychron's firmware with per-key RGB (the factory firmware does).
  Its keyboard must be in the per-key (solid) effect, e.g. set up once in https://launcher.keychron.com. Other boards need their own
  LED table in the script (`LED`).
- Python 3, no extra packages.
- Access to the keyboard's Raw HID node without root (below).

## udev rule (once)

The Raw HID interface (interface 1, usage page 0xFF60) is root-only by default. The rule gives only that interface to the user who is
logged in at the desktop (`uaccess`); the keyboard interface itself stays root-only, so nothing can read your keystrokes through it.

    sudo install -m 644 tools/udev/70-keychron-c3-pro-8k-rawhid.rules /etc/udev/rules.d/
    sudo udevadm control --reload
    sudo udevadm trigger --subsystem-match=hidraw

then unplug and replug the keyboard. Check: `ls -l /dev/hidraw*` shows `crw-rw----+` for one node of the Keychron.
The rule needs two lines because the vendor/product and the interface number belong to different udev parents.

## Windows (no udev)

Windows needs no rule and no admin rights: the Raw HID interface (usage page 0xFF60) of a keyboard can be opened by any user (only the
keyboard collection itself is protected). Two things differ from Linux because there is no udev and Python's `hidraw` files do not exist:

- The game streams on a loopback TCP port instead of a Unix socket (`HOTD2_LEDS=25995` or `127.0.0.1:25995`; it never listens on another interface).
- `tools/keychron_leds.py` reaches the keyboard through the `hidapi` package: `pip install hidapi`.

      python keychron_leds.py 25995              (leave it running)
      set HOTD2_LEDS=25995 && tod.exe <gamedir> --typing --tod-front --typing-reference tut.bank --tutorial 1

On Linux and the Pi nothing changed: Unix socket, `hidraw`, the udev rules.

## Raspberry Pi without a desktop (pi3)

`uaccess` needs a logged-in desktop seat, which a console-only Pi does not have. Use `tools/udev/70-keychron-c3-pro-8k-rawhid-pi.rules`
instead (same two lines, but the Raw HID interface goes to group `plugdev` with mode 0660; the keyboard interface stays root-only). Install it
like the rule above, no replug needed after `udevadm trigger`. Copy `tools/keychron_leds.py` next to the game; the `~/bin/todi18n` launcher starts it,
sets `HOTD2_LEDS=<game dir>/leds.sock` and stops it again with `todi18n stop`. Confirmed working on pi3 (2026-12-01).

## Running

    tools/keychron_leds.py /tmp/hotd2-leds.sock          # leave it running; it waits for the game and reconnects
    HOTD2_LEDS=/tmp/hotd2-leds.sock ./tod --tutorial 1   # the game (any way of starting it, the variable is all it needs)

Without the udev rule the script says so and stops; the game is not affected.

## Configuring the game correctly

- **Start the game the usual way** (`tools/pi/local/session/start_port_tod.sh`, or any launch with `--typing --tod-front --typing-reference <bank>`),
  with the data folder, `scenes` and `lang` of the same checkout as the build. Mixing a newer build with an older downloaded data folder
  gave empty menu entries.
- **German keycaps on the on-screen laptop:** the laptop follows the keyboard layout of the X server, and a nested Xephyr display is US. Set
  `HOTD2_KEY_LAYOUT=de` (or `language=de` in the settings file together with `HOTD2_KEY_LAYOUT=language`). The key lights do not depend on this: the
  stream carries key positions, so every layout lights the right physical key.
- **Sound:** SDL3 built with its PipeWire and PulseAudio backends (the default when their development packages are installed) opened a stream
  but played nothing on a PipeWire desktop. Either start the game with `SDL_AUDIODRIVER=alsa` (PipeWire's ALSA plugin plays it), or configure
  the build with `-DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF`. Without `--audio` the game is silent anyway.
- **Environment of a typical run:**

      tools/keychron_leds.py /tmp/hotd2-leds.sock &
      HOTD2_LEDS=/tmp/hotd2-leds.sock HOTD2_KEY_LAYOUT=de SDL_AUDIODRIVER=alsa tools/pi/local/session/start_port_tod.sh --tutorial 1 --audio

- **Key assignments of the keyboard:** this feature never writes them. If a key types the wrong character, check the keymap layer your
  system uses (Keychron's layer 2 is the Windows/Linux base layer) in the Keychron Launcher's keymap tab.

## What was found out about the keyboard (firmware `keychron/qmk_firmware`, branch `2025q3`, `keyboards/keychron/c3_pro_8k/iso`)

- 100 LEDs; LEDs 0-87 are the keys, the matrix map comes from command `0xA8 0x06` (6 rows x 17 columns).
- Per-key colours are `0xA8 0x0A [first, count<=9, h, s, v, ...]`; in the solid per-key effect the value is the global brightness, so a
  key cannot be switched off, only recoloured. That is why off = white and lit = red.
- `0xA8 0x02` saves to the keyboard's EEPROM; this script does not use it.

## Known gaps

- The game's key table indices 47-49 are not identified yet (they light nothing on the real keyboard). Enter (index 50), both Shift
  keys and the ISO key are mapped by LED position: Enter = LED 46 (the tall key's upper part), `#` (backslash position) = LED 62.
- The game's pulse is shown as a threshold: a key is red while its glow level is at least 0.9 (about two thirds of each 30-frame pulse).
