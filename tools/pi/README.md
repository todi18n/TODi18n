# Cross-building `play` for a Raspberry Pi 1 (ARMv6)

Nothing is compiled on the Pi. The toolchain and sysroot live outside the repo (paths are in `armv6-pi.cmake`):

1. Toolchain: Bootlin `armv6-eabihf--glibc--stable` (GCC 15.3), unpacked to `~/dl/bootlin-armv6-2026.08/x`.
2. Sysroot `~/dl/pi-sysroot/root`: the Raspbian trixie armhf `.deb`s `libc6`, `libc6-dev`, `libgcc-s1`, `linux-libc-dev`,
   `libdrm-dev`/`libdrm2`, `libgbm-dev`/`libgbm1`, `libasound2-dev`/`libasound2t64`, `libudev-dev`/`libudev1`, `libegl1`,
   `libgles2`, `libglvnd0` from http://raspbian.raspberrypi.com/raspbian (SHA-256 checked against `Packages.xz`),
   unpacked with `dpkg -x`, plus a symlink `root/lib -> usr/lib`. The Pi's own glibc (2.41) is the link target:
   Bootlin's glibc 2.43 would need symbols the Pi does not have. libstdc++ / libgcc are linked statically.
3. Configure and build:

```
cmake -S . -B ~/build/todi18n-pi1 -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/pi/armv6-pi.cmake -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS_RELEASE="-DNDEBUG -ffp-contract=off" -DTOD_SDL_GPU=OFF \
  -DFETCHCONTENT_SOURCE_DIR_SDL3=<SDL3-3.4.18 source> -DSDL_UNIX_CONSOLE_BUILD=ON \
  -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=ON -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON -DSDL_VULKAN=OFF \
  -DSDL_PULSEAUDIO=OFF -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_ALSA=ON -DSDL_DBUS=OFF -DSDL_IBUS=OFF
cmake --build ~/build/todi18n-pi1 --target play -j20
```

The result is a dynamic ARMv6 executable that needs `libgbm.so.1` on the Pi and loads libEGL / libGLESv2 at run time:
`sudo apt install --no-install-recommends libgbm1 libegl1 libgles2 libgl1-mesa-dri` (Mesa 26.2.2 from the Raspberry Pi
repository). Run it from the directory that holds `scenes/`: `./play game --renderer gles2`.

For the Pi 3 (aarch64) build and the Configuration Mode check on it see docs/tod-parity/config-mode/SPIKES.md, section "Raspberry Pi" (`tools/pi/aarch64-pi.cmake`, `tools/pi/check_config_pi.py`).
