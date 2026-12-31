#!/bin/bash
# Builds todi18n_VERSION_ARCH.deb from a finished Linux build (cross-compile elsewhere; never build on the Raspberry Pi).
#   installer/linux/build-deb.sh -b BUILD_DIR -v VOICE_DIR [-V VERSION] [-a ARCH] [-o OUT.deb]
# BUILD_DIR holds the `tod` and `todi18n-setup` targets (src/port/tod, todi18n-setup); VOICE_DIR is the folder with de/org/*.wav (game/voice).
# ARCH is the Debian architecture of the binaries (default: this machine's, dpkg --print-architecture), e.g. amd64 or arm64.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$here/../.." && pwd)
version=0.6.0 arch=$(dpkg --print-architecture) build= voice= out=
while getopts b:v:V:a:o: o; do
  case $o in b) build=$OPTARG;; v) voice=$OPTARG;; V) version=$OPTARG;; a) arch=$OPTARG;; o) out=$OPTARG;; *) exit 2;; esac
done
[ -n "$build" ] && [ -n "$voice" ] || { sed -n 2,6p "$0" >&2; exit 2; }
for f in "$build/src/port/tod" "$build/todi18n-setup"; do [ -f "$f" ] || { echo "missing $f" >&2; exit 1; }; done
[ -d "$voice" ] || { echo "missing voice folder $voice" >&2; exit 1; }
out=${out:-todi18n_${version}_${arch}.deb}

stage=$(mktemp -d "${TMPDIR:-/tmp}/todi18n-deb.XXXXXX")
trap 'rm -rf "$stage"' EXIT
chmod 755 "$stage"
lib=$stage/usr/lib/todi18n doc=$stage/usr/share/doc/todi18n
install -d "$lib" "$doc" "$stage/usr/lib/udev/rules.d" "$stage/etc/ufw/applications.d" "$stage/usr/lib/firewalld/services" "$stage/usr/bin" "$stage/usr/share/applications" "$stage/usr/share/icons/hicolor/256x256/apps" "$stage/DEBIAN"

strip="${STRIP:-strip}"
install -m 755 "$build/src/port/tod" "$lib/todi18n"
install -m 755 "$build/todi18n-setup" "$lib/todi18n-setup"
"$strip" "$lib/todi18n" "$lib/todi18n-setup"
cp -r "$root/lang" "$root/scenes" "$lib/"
rm -f "$lib"/lang/*.toml "$lib"/lang/*-clusters.txt   # build inputs of tools/import_typing_language.py, not read by the game
mkdir -p "$lib/voice" && cp -r "$voice"/. "$lib/voice/"
find "$lib" -type d -exec chmod 755 {} + && find "$lib" -type f ! -perm -u+x -exec chmod 644 {} +

install -m 755 "$here/todi18n" "$stage/usr/bin/todi18n"
install -m 644 "$here/70-todi18n-keychron.rules" "$stage/usr/lib/udev/rules.d/70-todi18n-keychron.rules"
# Firewall profiles for hosting a network game (docs/NETWORK.md): installed, never switched on. `sudo ufw allow from 192.168.0.0/16 to any app todi18n`
# or `sudo firewall-cmd --add-service=todi18n` opens exactly TCP and UDP 2300. A machine that only joins needs nothing.
install -m 644 "$here/ufw-todi18n" "$stage/etc/ufw/applications.d/todi18n"
install -m 644 "$here/todi18n-firewalld.xml" "$stage/usr/lib/firewalld/services/todi18n.xml"
echo /etc/ufw/applications.d/todi18n > "$stage/DEBIAN/conffiles"
install -m 755 "$here/postinst" "$stage/DEBIAN/postinst"
install -m 644 "$here/todi18n.desktop" "$stage/usr/share/applications/todi18n.desktop"
install -m 644 "$here/todi18n.png" "$stage/usr/share/icons/hicolor/256x256/apps/todi18n.png"
install -m 644 "$root/LICENSE" "$doc/copyright"
install -m 644 "$root/THIRD_PARTY_NOTICES.txt" "$doc/THIRD_PARTY_NOTICES.txt"

# A build with SDL's X11 video driver needs the X libraries; the console build (Raspberry Pi: KMS/DRM, GLES, no window system) needs Mesa's.
if grep -aq 'libX11.so' "$build/src/port/tod"; then
  depends="libc6, libstdc++6, libx11-6, libxext6, libxi6" recommends="zenity | kdialog, libvulkan1"
else
  depends="libc6, libgbm1, libegl1, libgles2, libasound2t64 | libasound2" recommends="libgl1-mesa-dri"
fi

size=$(du -sk --apparent-size "$stage" | cut -f1)
cat > "$stage/DEBIAN/control" <<CONTROL
Package: todi18n
Version: $version
Section: games
Priority: optional
Architecture: $arch
Installed-Size: $size
Depends: $depends
Recommends: $recommends
Maintainer: todi18n <todi18n@dasrapboard.de>
Description: The Typing of the Dead, in 33 typing languages
 A native port of The Typing of the Dead. It plays the original game from its own
 data files, which are not included: you need an unmodified US installation (Tod_e.exe
 and its folders). The first start asks for that folder, checks its files and prepares
 your data in ~/.local/share/todi18n; the original files are only read.
CONTROL
fakeroot dpkg-deb --build -Zxz "$stage" "$out" >/dev/null
echo "$out"
dpkg-deb --info "$out" | sed -n 1,14p
