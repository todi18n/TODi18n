# SVG support in the game: work unit (separate from Configuration Mode), 2026-11-11 - not started

Origin: Configuration Mode's film strip shows a flag per language. For now the flags are SVGs from Wikimedia Commons
rasterised **once, offline, to PNG** and shipped as PNG. The owner wants the game itself to be able to use SVG later.
This page only states the goal and the questions; it is deliberately not part of the Configuration Mode effort.

## Goal
Load `.svg` files at run time and draw them as sprites/textures at any size (menu icons first; later maybe HUD
elements), without pre-rendering per resolution. Flags are simple shapes, but Commons flags also use gradients, clip
paths, text-as-path and occasionally embedded images or filters.

## Questions to answer first
1. **Rasterise at load vs. at build.** Load-time rendering gives resolution independence (widescreen, scaling) but costs
   start-up time on the Pi 1 target (ARMv6, one core; see `RASPBERRY-PI-1-PORT.md`); cache the raster per size on first use.
2. **Library.** Candidates: `nanosvg` (single header, zlib licence, covers paths / fills / gradients, no filters / text -
   enough for flags, small) vs. `lunasvg` (more complete, C++17, needs plutovg) vs. `resvg` (best quality, Rust,
   heavy). Must build for x86-64, aarch64 and the ARMv6 cross toolchain, and be licence-compatible with the repo
   (`THIRD_PARTY_NOTICES.txt`).
3. **Supported subset and failure mode.** Define what is guaranteed (paths, rects, circles, polygons, linear / radial
   gradients, transforms, clip paths); what happens with an unsupported feature (log + fall back to the shipped PNG).
4. **Pipeline fit.** Where the rasterised bitmap enters the sprite system (`TodSprite`, typing-reference sprite ids, or the
   `UiFont`-style texture path used for glyph atlases) and how it is uploaded for the Vulkan / GLES2 renderers.
5. **Packaging.** `PACKAGING.md`: SVGs are text and small; decide whether the release carries SVG only, PNG fallbacks, or both.
6. **Testing.** Golden-image comparison per flag against the offline PNGs (tolerance), plus a fuzz / malformed-file test
   because user-shared dictionaries may eventually reference icons.

## Out of scope here
Animated SVG, CSS, scripts, external references, fonts, filters.

## Done when
A flag SVG renders in the film strip at the film strip's size on x86-64 and the Pi targets, the PNG fallbacks can be
removed from the release, and the licence notice is updated.
