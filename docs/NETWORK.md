# Network play: architecture and implementation

The main menu's **Network** entry plays the original's two-player Versus over a network, **between todi18n clients only**. It is a new session
layer (`src/net`), not DirectPlay and not compatible with the original game's peers. It is meant for machines on the same local network
(see "Scope").

Related: the screen is documented in `docs/tod-parity/menu/NETWORK.md`, the determinism work behind it in `docs/NETWORK-DETERMINISM.md`,
a browser transport (designed, not built) in `docs/NETWORK-WASM.md`.

## Design

Lock-step, like the original: every frame both machines exchange their input and run the same `World::Step`. That works because the
simulation is a function of its inputs (see `docs/NETWORK-DETERMINISM.md`: `-ffp-contract=off`, the portable math in `src/game/dmath.h`).
Nothing but input, a few settings and a periodic state digest crosses the wire.

| Part | Where |
|---|---|
| Session: handshake, settings, per-frame exchange, resend, time-out, digest check | `src/net/session.*` |
| Transports: `NativeTransport` (TCP for the handshake and settings, UDP for the frames), `MemoryTransport` (tests) | `src/net/` |
| The game side: the host program's session, implements `game::WorldNetwork` | `src/port/play/net_bridge.*` |
| The NETWORK CONNECTION screen (Join / Create / Exit, address entry, PLEASE WAIT, FAILED!!, CANCEL!!) | `src/game/world_tod_network.cpp` |
| State digest | `src/game/world_digest.h` (`game::WorldDigest`) |
| Tests | `tests/net_test.cpp`, `tests/typing_race_test.cpp`, `tools/check_network.sh`, `tools/check_network_after_local.sh` |

## How a network game runs

1. **Create Session** hosts: `WorldNetwork::Host(settings)` with this machine's saved Difficulty / Life / Continue / Word Size and the
   dictionary language. **Join Session** connects to a typed address (`a.b.c.d[:port]`, default port 2300). Both show PLEASE WAIT while
   `Poll()` runs; Escape cancels (F9 on Android, where the TV firmware swallows Escape); a failure shows FAILED!!, which any key leaves.
   A host waits for a joiner as long as it takes; the connect and handshake time-outs start when someone connects.
2. When the session is up the screen sets `World::NetworkStartRequested()`. `play.cpp` (`startNetworkGame`) destroys the `World`, builds a
   new one and boots it with `cfg.portNetwork` and the host's rules (`WorldConfig::netSettings`): the Arcade entry's Chapter Select, with
   the Mode Select and its countdown as in the original. A fresh boot on both machines is what makes the two simulations equal.
3. Every frame the local keyboard input (always gathered as player 0) is exchanged (`NetBridge::Exchange`). The host is slot 0, the guest slot 1
   on both machines. While the peer's packet is missing the loop does not step the world; input gathered meanwhile joins the next frame.
4. A state digest is exchanged every 300 frames; a difference ends the session with OUT OF SYNC.
5. A failed session ends the network game. As in the original, a message (TIME OUT. DISCONNECTED., PLAYER2 / PLAYER1 DISCONNECTED.,
   FAILED. DISCONNECTED.; the port adds OUT OF SYNC.) is drawn at the bottom of the screen for 800 frames and the game keeps playing locally.
   Escape on the Mode Select is Back, as in the original, and ends the session.

`--net-host` / `--net-join ADDR` / `--net-port N` start a session without the menu (used by the test scripts). The game folder's
`typing_reference.bank` must contain the Network sprites (`todi18n-setup mkbank` builds them; an older bank makes the Network entry do nothing).

## Input delay

The input sent with frame f is applied on both machines at frame f + D, so a frame waits only for a packet sent D frames earlier. The host
measures the round trip in the handshake (5 pings, the second worst) and announces D with the settings: `Session::DelayForRtt` =
ceil((rtt / 2 + 16.7 + 10) / 16.7), clamped to 1..8. On a wired LAN the result is 3 (the peer answers once per frame, which inflates the
measured round trip); on Wi-Fi to a TV box it was 8. Measured with a forced delay between two machines on a LAN: 1 is too small, 2 is
nearly as quiet as 3, and 3 is what the rule gives and what stays. At the end of a session each machine prints the delay, the round trip
and how many frames had to wait.

## Settings, word lists, typing profile

- **Settings** (difficulty, lives, continues, word size, language) come from the host.
- **Typing profile:** a network game has none, otherwise each machine's own results file would make the two simulations diverge at the result screen.
- **Word lists:** the host's edits of the game's language (`DictionaryUserJson`) travel with the settings in 3900-byte chunks with
  acknowledgements (at most 4 MB). The guest switches to the host's language and plays with the host's edits installed in memory only
  (`DictionaryNetworkInstall`); its own files are neither read nor written until `DictionaryNetworkEnd`, called when the session ends, gives
  its own lists and language back. When the guest has different edits of its own, the Network screen asks first (Play with the host's word
  lists / Export my word lists / Cancel). The host starts only after the guest's go-ahead. The saved language setting is ignored while a
  network game runs, so a guest with another saved language still plays the host's.
- **Keyboards:** every local keyboard types for the local player in a network game, whatever the Keyboard setup assigned to slot 2.

## Pause screen and the digest

The pause screen's keys (Up / Down / Enter / Esc / F10 and typed row names) are sent with the input and applied on both machines in the same
frame, only from the player who paused. "Exit to main menu" ends the session on both sides.

The digest mixes the HUD sprites bit-exactly, except while the world is paused (the pause screen names its keys per platform: "F9" on
Android, "Esc" elsewhere). Rule: nothing that depends on the machine (labels, key names, fonts, window size) may reach the digest. If a
false desync appears, compare the two state logs: the `t d s` columns are the typing, draw and sprite hashes, so a difference in `s` alone
is a display difference.

## Word race

In a network game a word is not locked to the player who started it (as in the original's VS CPU mode). Both players may type it; the
first to finish scores it and it retires for the other, who loses the progress on it. Active words never share a first letter. Coop still locks.

## Finding a host

Join Session first looks for a host on the local network (`src/net/discovery.*`), so nobody has to type an address. The client broadcasts a
probe (`TODQ` + its protocol version, `net::kProtocolVersion`) to UDP port 2300, the session's default port: the limited broadcast, the
directed broadcast of every up interface, and 127.0.0.1. A host that waits for a joiner answers the sender with `TODR`, its protocol version
and its TCP session port, from the same UDP socket that carries the frames once the session is up (`AnswerProbes`, called from
`NativeTransport::Poll` until someone connects; a host that already has a peer answers nobody). The client keeps the answers of its own
version and takes the host's address from the datagram's source address. Builds with another protocol version (bumped for every wire or simulation-rule change) are not offered and refuse a handshake with
DIFFERENT VERSION. Probes repeat every 250 ms; the search ends 300 ms after the
first answer or after 1.5 s.

One host found: the screen connects at once. None: the INPUT IP ADDRESS screen, as before (broadcast does not cross routers, and Wi-Fi
access points may isolate clients). Several: the same screen with the first host's address prefilled. A host on another port
(`--net-port`) is not found, because clients probe 2300 only; its players type the address with the port (`a.b.c.d:port`).

The Windows installer adds two inbound firewall rules, one for TCP and one for UDP, each only for `todi18n.exe`, only port 2300 and only from
the local subnet (all profiles), so that a host is reachable without a prompt (`installer/todi18n.wxs`, WiX Firewall extension). A host on
another `--net-port` is not covered. A machine that only joins needs no rule: Windows lets the replies to its own connection and datagrams in. A run of the plain exe from a build folder gets
Windows' own prompt instead. The .deb does not open anything by itself (Debian and Ubuntu ship no active firewall, and a package does not
change one), but installs the profiles `/etc/ufw/applications.d/todi18n` and `/usr/lib/firewalld/services/todi18n.xml`, so a host behind ufw
or firewalld opens exactly TCP and UDP 2300 with one command: `sudo ufw allow from 192.168.0.0/16 to any app todi18n` (use your own subnet) or
`sudo firewall-cmd --add-service=todi18n` (`--permanent` to keep it). A machine that only joins needs no rule.

## NAT

A NAT rewrites the UDP source port. `NativeTransport::RecvDatagram` therefore sends to the port the peer's datagrams come from (from the
peer's IP), not to the port the peer announced over TCP. Without a NAT nothing changes. `tests/net_test.cpp` simulates this.

## Scope

Network play is meant for machines on the same local network. The game is first of all a local arcade game. Exposing a port to the
internet (port forwarding, firewall rules, play across home networks, VPN links) has **not been tested** and is not a goal; it may
work, but nothing promises it.

## Verification

- Platforms that played a network game against each other: Linux x86-64, Windows x64 (MSVC), Android ARM32 (TV box over Wi-Fi) and the
  Android emulator. Long sessions (tens of thousands of frames, a full Arcade run) ended with identical state logs on both sides.
- Also checked: a game started by a process that had already played a local game; a guest that played first; German as the language;
  a peer leaving cleanly or the connection dropping; the unfocused window; Escape / F9 on the Mode Select; pausing from either side.
- `tools/check_network.sh GAME_DIR TOD_BIN [FRAMES]`: two headless processes play a game over loopback and must end with identical state
  logs and screenshots. `tools/check_network_after_local.sh`: the same after a local game. `tools/check_determinism.sh`: a recorded game
  replays bit for bit across builds.
- Debug aids (environment variables): `TOD_STATE_LOG=file` (a per-frame digest), `TOD_AUTOTYPE=1` (a debug typer for the local slot),
  `TOD_INPUT_LOG` / `TOD_INPUT_REPLAY`. To debug a desync, run both sides with `TOD_STATE_LOG` and compare the logs by frame number (the lines
  before the game starts differ: each side logs its own menu frames); the first differing frame and column say what diverged.

## Not done

- The browser transport (`docs/NETWORK-WASM.md`) is designed, not built.
- Configuration Mode word lists of languages other than the game's language, and keyboard layout settings other than the language code,
  do not travel.
