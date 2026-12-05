# Evaluation: replacing the lobby server with iroh (2026-12-01)

Status: **evaluated, not adopted.** No code was written. This records what was checked and why, so the question need not be
re-researched. Sources were the iroh landing page and the docs pages for `iroh-gossip`, `iroh-docs` and iroh discovery,
read on 2026-12-01. The crates' source was not read and nothing was prototyped, so API details below are unverified.
Re-check versions before acting: at the time, iroh was 1.5.0, `iroh-gossip` 0.103.0 (docs.rs listed no version for `iroh-docs`).

## Today's stack (see `notes/agents/netplay.md`, `server/lobby/README.md`)

- `src/port/net/netplay.{h,cpp}`: deterministic lockstep (`H2NP` over UDP), direct-first with relay fallback, STUN, rejoin.
- `server/lobby/lobby_server.py`: room directory (`H2LB`) **and** an authenticated UDP relay.
- `server/lobby/rankings.py` + `src/port/net/leaderboard.cpp`: leaderboards (`H2RK`), SQLite, same host and port.
- Default lobby `kDefaultLobby` in `src/port/tools/play.cpp` is a raw IP. It can be overridden (`--lobby`, `HOTD2_LOBBY`,
  `lobby=` in settings).
- The `tod` target links `src/port/tod/net_stub.cpp` instead and opens no sockets.

## iroh as the transport

iroh dials peers by public key over QUIC, tries a direct path first and falls back to relays (free public relays with rate
limits and no uptime guarantee, or self-hosted).

Would replace: STUN, hole punching, the direct/relay probing in `netplay.cpp`, the relay half of the lobby server (envelope,
tokens, rate limits), token authentication (identity becomes the key), and the single 60 KB UDP rejoin packet (streams).

Would not replace: room discovery, leaderboards, lockstep, `WorldHash`, input-delay logic.

Costs: Rust dependency in a C++ project (the landing page lists a C binding but not its API, maturity or datagram support;
unconfirmed); cargo in the Windows x64, Linux and Pi builds plus packaging/verification scripts; lockstep wants unreliable
datagrams, not streams (support unconfirmed); a new protocol means a `kBuildId` bump and invalidated rejoin tickets; all
`netplay_*_smoke.py` runs would need re-validating.

## iroh-gossip for room discovery: not sufficient

A room directory maps naturally to gossip (hosts broadcast signed announcements on a per-build topic; browsers expire them
by TTL), but:

1. **Bootstrap.** `subscribe(topic, bootstrap_peers)` needs an existing peer, and players are online only sometimes. An
   always-on node stays necessary. Its address would be an endpoint ID resolved through discovery (default servers run by
   n0, self-hostable), so it could move without a client release.
2. **5-digit private codes.** A code cannot be resolved without a directory. Announcing a hash of it on the global topic
   works but makes all 100,000 codes brute-forceable offline and drops server-side checking.
3. **Abuse and privacy.** No rate limits; announcements would need signing by the app; swarm members learn hosts' endpoint
   IDs and can resolve addresses.
4. **Maturity and binding.** 0.x crate; no non-Rust bindings listed, so a Rust shim (tokio, iroh, gossip) with a C ABI
   would be ours to maintain.

## iroh-docs for leaderboards: not suitable

A replicated key-value store with a shared write secret (`NamespaceSecret`) and peer-to-peer sync:

1. The write secret would ship in every client, so anyone could write arbitrary entries. Nothing validates at write time.
2. `rankings.py` dedupes by run ID, caps rows per board, uses return-routability cookies and per-IP limits, filters names and
   retains data. A replicated store would leave all of that to each reader; the docs page documents no pruning, so one
   spammer would bloat every replica and could not be removed without a trusted writer.
3. Clients would scan and sort whole sets instead of receiving the top rows.
4. Data exists only while some peer holding it is online, so a persistent seed node (a server) is needed anyway.
5. Heavy for ~25-byte rows: entries are hashes pointing to blobs, so `iroh-blobs` and `iroh-gossip` come along, plus a client
   redb file.

A server-as-sole-writer variant would keep all trust on the server but still need an authenticated submission path, so
it would add a read path only. It would not remove the server.

## Conclusion

- Leaderboards want a central authority; iroh does not change that.
- Gossip would shrink the server to a bootstrap node plus leaderboards. The server still exists, and the Rust shim and loss
  of abuse control are new costs.
- The transport-only option (iroh in place of STUN, direct/relay and the relay server) is the one with a real benefit.
  It was not adopted because the current stack works and is tested.
- Cheaper fix for the hardcoded IP: change `kDefaultLobby` to a DNS name, so the server can move without a client release.

If revisited, spike in this order: (1) iroh's C API, datagram support and builds for Windows x64 / Linux / Pi; (2) a second
transport behind `Session`, with the lobby kept for discovery; (3) the existing `tools/netplay_*_smoke.py` runs; (4) only
then remove the relay code. Bump `kBuildId` when the protocol changes.
