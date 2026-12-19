# Plan: build the release packages on a tag (GitHub Actions)

Status: written (`.github/workflows/release.yml`, `.github/actions/fetch-voice`), not yet run; it first runs after the next snapshot. Today a release is built by hand: the `.deb` files and the APK on the laptop, the `.msi` on the Windows
box (docs/PACKAGING.md, docs/ANDROID-INSTALL.md). Goal: pushing a tag `vX.Y.Z` to github.com/todi18n/TODi18n builds the four packages and
`SHA256SUMS` and attaches them to a **draft** release whose description is the tag message. A person reads the draft and publishes it.

GitHub is a write-only mirror (one squash commit per snapshot), so the workflow file travels with the next snapshot and runs only there.

## Decisions needed first

1. **The voice WAVs.** The `.deb`s and the `.msi` bundle 256 German WAVs from `game/voice`. That folder is git-ignored and absent on GitHub.
   They are generated (`lang/voice-lines.json`) with a tool that cannot run in CI. Options:
   - A. Keep them out of git; the workflow downloads them from a private place (a private release asset of a second repo, read with a token
     stored as a repository secret). The public repo stays small.
   - B. Commit them (about 50 MB of binary, forever in history, and every later change adds to it). Simplest workflow, hardest to undo.
   - C. Ship packages without the voice, a separate voice package later. Changes what users get; not a CI question.
   Recommendation: A.
   **Decided: A, as a private repo with a deploy key.** `github.com/todi18n/TODi18n-voice` (private) holds `de/org/*.wav` (256 files,
   about 49 MB), tagged `voice-N`. It is read with a read-only deploy key whose private half is the secret `VOICE_DEPLOY_KEY` of the public
   repo (a deploy key never expires and sees only that repo; a fine-grained token would expire and is tied to the account). The workflow
   clones the pinned tag, copies the WAVs to `game/voice/de/org` and fails unless there are 256. The repo is never pushed to except by
   hand, and may be squashed when the voice set changes. This keeps the WAVs out of the public history, not out of the packages: the
   `.deb`s and `.msi` still contain them.
2. **The APK signing key.** An update installs over an installed app only with the same key. Either store `~/.android/todi18n-debug.keystore`
   as secrets (keystore base64, passwords) so CI APKs update over the ones built so far, or create a proper release key now (the open item in
   docs/ANDROID-PORT.md) and accept one uninstall for the current testers. Either way the key is never committed.
   Recommendation: use the existing key as secrets now; switch to a release key as a separate step.
   **Decided: a release key now** (`~/.android/todi18n-release.keystore`, fingerprint in docs/ANDROID-PORT.md), accepting one uninstall on
   the current devices. Secrets in `todi18n/TODi18n`: `ANDROID_KEYSTORE_B64`, `ANDROID_KEYSTORE_PASSWORD` (one password, PKCS12),
   `ANDROID_KEY_ALIAS` (`todi18n`). `tools/android/build-apk.sh` reads them as `KEYSTORE`, `KS_PASS`, `KS_ALIAS`.

## Workflow shape

`.github/workflows/release.yml`, trigger `on: push: tags: ['v*']`, version = tag without the `v`. One job per artifact, one final job to collect.

| Job | Runner | What it does |
| --- | --- | --- |
| `deb-amd64` | `ubuntu-24.04` | install SDL build dependencies (X11 headers, ALSA, `fakeroot`), `cmake -DCMAKE_BUILD_TYPE=Release -DTOD_ALLOW_64BIT=ON`, targets `tod todi18n-setup`, `installer/linux/build-deb.sh -V $VERSION` |
| `deb-arm64` | `ubuntu-24.04-arm` (free for public repos) | same, with the Pi console configuration of the 0.1.0 arm64 deb (`SDL_KMSDRM=ON SDL_X11=OFF SDL_WAYLAND=OFF SDL_UNIX_CONSOLE_BUILD=ON TOD_SDL_GPU=OFF`, libdrm/gbm/egl/gles dev packages), `-a arm64`; the deb is built on the runner, not on a Pi |
| `msi` | `windows-2025` | MSVC (`ilammy/msvc-dev-cmd`), Ninja, targets `tod todi18n todi18n_ca todi18n-setup`, `dotnet tool install --global wix` (pinned v7), `wix eula accept wix7`, `wix extension add -g WixToolset.UI.wixext`, `installer\build-installer.ps1 -Version $VERSION` |
| `apk` | `ubuntu-24.04` | voice step, NDK 28.2.13676358 and build-tools 36.0.0 via `sdkmanager` (versions pinned like `tools/android/build-apk.sh`), keystore from the secret, `tools/android/build-apk.sh` |
| `release` | `ubuntu-24.04`, needs all four | download the artifacts, rename to `todi18n_X.Y.Z...`, `sha256sum` into `SHA256SUMS`, `gh release create vX.Y.Z --draft --notes-from-tag` with the files |

Voice step (decision 1) in `deb-*` and `msi` (`shell: bash` on Windows): write `VOICE_DEPLOY_KEY` to a temp file (mode 600), `git clone --depth 1
--branch voice-1` of `git@github.com:todi18n/TODi18n-voice.git` with `GIT_SSH_COMMAND="ssh -i KEY -o IdentitiesOnly=yes"`, delete the key,
copy `de/org/*.wav` into `game/voice/de/org`, then fail if the count is not 256. The `apk` job uses the same step: `tools/android/build-apk.sh` bundles `game/voice/<lang>` as `lang/<lang>/voice` (the game's fallback lookup; `TodActivity` unpacks it with `lang/`), which makes the APK about 64 MB; `NO_VOICE=1` builds without.
Also fail the job when a version string in the sources differs from the tag (manifest `versionName`, `build-installer.ps1`, `build-deb.sh`
defaults), so a tag on an un-bumped tree cannot produce mislabelled packages.

Permissions: `contents: write` on the `release` job only; the other jobs get `contents: read`. Third-party actions pinned by commit SHA.
The repository is public, so the minutes are free; the secrets are not exposed to pull requests from forks (the workflow only runs on tags).

## Things to verify before trusting it

- First run on a throwaway tag (`v0.2.0-ci1`) in a draft release, then delete both. Compare against `release-0.2.0`: file list of each deb
  (`dpkg-deb -c`), `Depends` lines (amd64: libx11/libxext/libxi; arm64: libgbm1, libegl1, libgles2, libasound2), MSI size, the APK's
  `apksigner verify --print-certs` fingerprint against the installed one.
- The arm64 deb: install on the Pi 3/4 (the Pi 1 is armv6 and is not covered by this package, see docs/RASPBERRY-PI-1-PORT.md).
- `-ffp-contract=off` is set by the CMake Release flags; the checks that compare game logic run on the laptop and are not part of CI.
- SDL3 and HarfBuzz are fetched from pinned URLs with hashes; the runner needs network, nothing else.
- Binaries from CI will not be byte-identical to the laptop's (compiler versions differ). Acceptable; the checksums are those of the CI files.

## Steps

1. Decide 1 and 2 above (user).
2. Voice repo: the local clone `~/projects/todi18n-voice` (one commit, tag `voice-1`) exists. The user creates the private repo
   `todi18n/TODi18n-voice` and pushes it (alias `github-todi18n`), generates a key pair (`ssh-keygen -t ed25519 -N '' -C voice-ci`), adds the
   public half as a read-only deploy key there and the private half as the secret `VOICE_DEPLOY_KEY` in `todi18n/TODi18n`. The keystore
   secrets are set the same way (user, on GitHub as `todi18n`).
3. Done: `release.yml` and the `fetch-voice` action are in the private repo (scrub rules respected). Tags must be annotated (`git tag -a`): the draft's text is the tag message. A CI test tag `v0.2.0-ci1` is checked against the sources' `0.2.0`; the msi gets the base version, the others the full one.
4. Publish it with the next snapshot (the usual procedure), tag `v0.2.1-ci1`, fix what breaks, compare as above.
5. Document it in docs/PACKAGING.md ("Releasing") and shorten the manual recipes to a fallback; the Windows box stays the fallback for the msi.
6. Next real release: bump the versions, snapshot, tag, review the draft, publish.

## Not covered

Code signing of the `.msi` and `.deb` (unsigned today), an apt repository, F-Droid or Play distribution, automatic snapshot publication
(the squash and scrub stay manual on purpose).
