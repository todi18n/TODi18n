# Network play in a browser (wasm): what it needs

Status 2027-01-02: the wasm port exists (docs/WASM-PORT.md) and **the WebRTC transport is built and tested (section "Implementation status" at the end)**; the page's signalling UI, the game screens and the
connection to the game's network bridge are not. Originally this note recorded what a browser build of the network layer needs, so
the work can start from here once there is a wasm port. `src/net` was shaped for it: `Session` (handshake, settings, lock-step, resend,
time-out) talks only to the `Transport` interface (`src/net/transport.h`); a browser build adds one more `Transport`.

## Why the native transport cannot be used

A browser page cannot open raw TCP or UDP sockets and cannot listen. Emscripten's POSIX socket emulation only tunnels through a WebSocket to a
proxy, so it never reaches another browser directly. The options are:

| Option | Reaches another browser | Datagram-like channel | Needs |
|---|---|---|---|
| **WebRTC data channels** | yes, peer to peer (on a LAN the traffic stays on the LAN) | yes (unordered, `maxRetransmits: 0`) | a way to swap the connection offers (signalling) |
| WebSocket to a relay | only through the relay | no, TCP only: a lost packet stalls all later ones | a relay server somewhere |

WebRTC is the choice: two data channels per connection map onto the two channels of `Transport`.

| `Transport` | WebRTC |
|---|---|
| `SendReliable` / `RecvReliable` | a channel with defaults (ordered, reliable); one message per `send()` |
| `SendDatagram` / `RecvDatagram` | a second channel with `ordered: false, maxRetransmits: 0` |
| `Host()` / `Join(address)` | creating the offer / applying a pasted or received offer, see "Signalling" |
| `Poll()` | `Pending` until both channels are open, `Failed` on ICE failure or close |
| `Close()` | `RTCPeerConnection.close()`; the peer's reliable channel reports closed (-1) |

## Signalling: how two browsers find each other

A WebRTC connection starts with each side handing the other a small text blob (SDP offer, then answer, with ICE candidates). Something has to carry
those two blobs. Choices, cheapest first:

1. **Copy and paste.** The host's Create screen shows a code (the offer, deflated and base64-encoded, one screen of text or a QR code); the
   client pastes it into Join and gets an answer code to read back to the host. No server at all, and works on a LAN with no internet. Awkward but
   dependable; a good first version.
2. **A tiny signalling server** that maps a short room code (four letters) to the blobs. Any HTTPS host can run it (a few dozen lines); it sees
   only the blobs, never the game traffic. Needed for a pleasant Join screen.
3. Same-origin tabs can use `BroadcastChannel`, which is only useful for testing two tabs on one machine.

The original's INPUT IP ADDRESS screen does not fit: a browser cannot connect to an IP. `Join(address)` takes whatever text the screen collects
(a room code or a pasted blob). The NETWORK CONNECTION screen would need an extra step for option 1 (show the offer, accept the answer) and a
different text field. The screen's art stays the same; typed characters would be letters instead of digits.

## Same network, two browsers

- ICE finds the direct LAN path by itself when both browsers are on the same subnet. Browsers hide local IPs behind **mDNS names**
  (`xxxx.local`); both machines must resolve each other's through multicast DNS. That fails on networks that block multicast or isolate clients
  (many guest Wi-Fi setups). Then a STUN server is needed, which means internet access, and with a symmetric NAT even that fails (a TURN relay).
- The page must be served over HTTPS (or from `localhost`) for WebRTC and for several storage APIs.
- Both pages must load the same build: the version in the hello message already rejects a mismatch ("DIFFERENT VERSION."), and the lock-step needs
  identical simulation code.
- A native todi18n client could join a browser host only through a native WebRTC library (libdatachannel is the usual choice, with the same two
  channels). Not planned; browser-to-browser is the goal.

## Determinism in wasm

WebAssembly floating point is IEEE-754 with no fused multiply-add and no x87 extended precision, so it has the property `-ffp-contract=off`
enforces natively. `game::dm` supplies the transcendental functions (Emscripten would otherwise use its own libm, as bionic differed from glibc).
Before shipping, the replay in `docs/NETWORK-DETERMINISM.md` (`tools/check_determinism.sh`) must be run in the wasm build and compared with the
desktop's state log. The digest exchange (planned step 2) is the safety net.

## What else a wasm port changes for the session layer

- **No blocking and no threads.** `Session` is already non-blocking and is polled once per frame, which fits the browser's main loop. The wasm
  `Transport` must be driven by the browser's event callbacks (`onmessage`, `onopen`, `onclose`) that fill queues which `Recv*` drain; build with
  Emscripten's `EM_JS`/`EM_ASYNC_JS` or JavaScript glue through `emscripten::val`.
- **Time.** `Session` uses `std::chrono::steady_clock`, which Emscripten maps to `performance.now()`. A background tab is throttled to about one
  frame per second: a paused tab looks like a stalled peer, so keep the 10 s time-out and add a visible "waiting for the other player" message.
- **Packet sizes.** Datagrams stay under 512 bytes and reliable messages under 4000, inside the data channel limits (about 16 KiB reliably across
  browsers; unreliable messages should stay below the path MTU, about 1200 bytes).
- **Game data.** The wasm port needs its own answer for the user's game installation (the app reads a pristine US install); the network layer is
  unaffected.

## Work list when the wasm port starts

1. A `WebRtcTransport : Transport` (one file, JavaScript glue plus a queue class). Implementing it against `transport.h` is the whole job for the
   session layer; `Session` does not change.
2. Signalling: copy and paste first, a room-code server later.
3. Adapt the NETWORK CONNECTION screen's Join and Create flows for offer / answer text (in `src/game/world_tod_network.cpp`).
4. Run the determinism replay in wasm and in two browsers.
5. A `net_test` variant that runs the same session tests over the WebRTC transport (headless Chromium), after the memory-transport tests in
   `tests/net_test.cpp` already pin down the `Session` behaviour.

## Implementation status (2027-01-02)

Built: `src/net/webrtc_transport.{h,cpp}` (`net::WebRtcTransport`, wasm only) and `src/net/webrtc_library.js` (an Emscripten `--js-library`, linked into every wasm program that links `tod_net`).
- One `RTCPeerConnection` per transport with the two channels: `rel` (ordered, reliable) and `dg` (`ordered: false, maxRetransmits: 0`). Messages are whole, received into queues by the event callbacks,
  drained by `Recv*`; `Poll()` is Pending until both channels are open, Failed on a failed or closed connection or when the peer's reliable channel closed; the receive after a close reports -1.
  `Close()` followed by `Host()`/`Join()` opens a new peer (the session layer resets its transport between games).
- **Signalling is the page's job, not the transport's**, through `Module.todNet` (plain JS, usable from any page code or a test): `offer(id)` (host) -> code, `answer(id, offerCode)` (client) -> code, `accept(id, answerCode)` (host).
  A code is the session description with all ICE candidates already gathered (no trickle), deflated (`CompressionStream`, `deflate-raw`) and base64url-encoded: about 670 characters each, one paste. `Module.todNet.onOpen(id, role)`
  is called whenever a transport opens a peer, so a page can show its UI at that moment. `Module.todNetIceServers` holds the STUN/TURN servers: the page sets `stun:stun.cloudflare.com:3478` (free, unlimited; the browser asks it for its public address and sends nothing else), `?stun=none` turns it off, `?stun=stun:host:port` picks another. The library itself defaults to none. The panel says which server is asked. A TURN relay (symmetric NATs) is not set up; Cloudflare's costs $0.05/GB after 1,000 GB a month and needs a small Worker to issue credentials.
- **Test**: `webrtc_transport_test` (wasm target, run in headless Chromium: `tools/wasm/serve.py build-wasm 8766`, then `node tools/wasm/browser_run.mjs http://localhost:8766/webrtc_transport_test.html 25 out.png`).
  Two peers in one page, the codes swapped by the test: ordered reliable messages both ways up to 4000 bytes (and the 4001-byte refusal), a burst of 20 datagrams, close seen by the peer as -1, and **a full `net::Session`
  handshake plus 300 frames of lock-step with input checks over it**. Passes (3 of 3 runs). It is a single page, so it does not show two real browsers or machines, and Chromium's mDNS candidate hiding was not the problem on one page.
- **In the game** (2027-01-02): `play::NetBridge` creates a `WebRtcTransport` under `__EMSCRIPTEN__` (`Search()` is false: no broadcast in a browser). `WorldNetwork::NeedsAddress()` (false in the browser build) sends
  Join Session straight to PLEASE WAIT instead of INPUT IP ADDRESS; Create Session waits as before. The page (`src/wasm/index.html`, `netPanel`) shows a panel when the game opens a peer: the host gets its code with a
  Copy button and a box for the reply; the guest pastes the host's code, presses Create reply and gets the reply code to send back. The panel closes when the connection is up, failed, or Cancel is pressed
  (`Module.todNet.cancel(id)`; the game then shows FAILED!!).
- **Two pages, one Chromium** (`tools/wasm/net_two.mjs`: two windows, the script carries the codes between them as two players would, keys through DevTools): Create / Join, a 669-character offer and 671-character reply,
  the handshake, "network game started: slot 0 / slot 1", the intro skipped on both, and **60 s of the Arcade stage running on both pages with the same state on screen (same tiles and zombies, CONTINUE? 9)
  and no desync report** (the digest check runs every 300 frames). Each page needs a window of its own: a background tab stops its animation frames and with them the game loop.
- **Determinism replay in wasm against the desktop** (2027-01-02, `tools/wasm/check_determinism.sh`): the x86-64 Linux recording replayed in the wasm build gives the same state digest on **all 19,870 frames**
  (details in NETWORK-DETERMINISM.md). A wasm page and a native client could therefore agree, should a native WebRTC client ever exist.
- Not done: a run across two machines or through
  a NAT (STUN), a wasm page against a native client (impossible by design), the page panel's look on a phone, a QR code instead of a long paste, a room-code server, text on the game screen telling
  the player to use the page's panel (the screen shows PLEASE WAIT; the panel is on top of the canvas).

**The other browser leaves mid-game** (found by trying Firefox host against a Chromium guest, 2027-01-02): closing the guest's window used to freeze the host for the ICE time-outs plus the session's 3 x 10 s.
Now (1) a page that goes away (`pagehide`, `beforeunload`) closes its peers, so the other side's channel closes at once: **0.3 s** until the host shows `PLAYER2 DISCONNECTED.`; (2) a link that stays in the
ICE state `disconnected` for 4 s counts as broken: a **crashed page** (`Page.crash`, no unload event) is noticed after **9.4 s** instead of about 30 s. `LEAVE=close|crash node tools/wasm/net_two.mjs ...` measures both.
Still no on-screen text while the game waits for the peer (the screen just stops); 9 s of that after a crash or a lost connection.
