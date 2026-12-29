#!/usr/bin/env bash
# 构建 .deb 包 (不依赖 dpkg-buildpackage/debhelper，在 Arch 上也能用)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PKG=sowon-personal
VERSION="$(sed -n '1s/^[^ ]* (\([^)]*\)).*/\1/p' "$ROOT/debian/changelog")"
if [ -z "$VERSION" ]; then
  echo "error: cannot parse version from debian/changelog" >&2
  exit 1
fi

case "$(uname -m)" in
  x86_64|amd64)   DEBARCH=amd64 ;;
  aarch64|arm64)  DEBARCH=arm64 ;;
  armv7l)         DEBARCH=armhf ;;
  i?86)           DEBARCH=i386 ;;
  *)              DEBARCH="$(uname -m)" ;;
esac

OUTDIR="${OUTDIR:-$ROOT/dist}"
STAGE="$ROOT/build/deb"
rm -rf "$STAGE"
mkdir -p "$STAGE/pkg" "$STAGE/DEBIAN" "$OUTDIR"

make -C "$ROOT" PREFIX=/usr
make -C "$ROOT" PREFIX=/usr DESTDIR="$STAGE/pkg" install

# Debian 规范: man 手册需要 gzip 压缩，版权文件放在 /usr/share/doc/<pkg>/
gzip -9n "$STAGE/pkg/usr/share/man/man6/sowon.6"
install -Dm644 "$ROOT/debian/copyright" "$STAGE/pkg/usr/share/doc/$PKG/copyright"

# 生成 md5sums (文件树内相对路径)
(
  cd "$STAGE/pkg"
  find . -type f -printf '%P\0' | sort -z | xargs -0 md5sum > "$STAGE/DEBIAN/md5sums"
)

INSTALLED_SIZE="$(du -sk "$STAGE/pkg" | cut -f1)"
cat > "$STAGE/DEBIAN/control" <<EOF
Package: $PKG
Version: $VERSION
Architecture: $DEBARCH
Maintainer: Sherfiter <sherfiter@users.noreply.github.com>
Installed-Size: $INSTALLED_SIZE
Depends: libc6, libx11-6, libxrandr2, libgl1, libglx0, libgtk-3-0, libayatana-appindicator3-1, libgdk-pixbuf-2.0-0, libglib2.0-0, libgio-2.0-0, libgobject-2.0-0
Section: utils
Priority: optional
Homepage: https://github.com/Sherfiter/sowon-personal-windows-verison
Description: Hand-drawn jittery style clock, stopwatch and countdown
 A desktop timer based on RGFW and OpenGL. It provides clock, stopwatch
 and countdown modes with hand-drawn wiggling digits and a walking
 penguin animation. Personal edition of tsoding/sowon with Linux
 packaging and desktop integration.
EOF

find "$STAGE/pkg" -type d -exec chmod 0755 {} +
chmod 0755 "$STAGE/DEBIAN"
chmod 0644 "$STAGE/DEBIAN/control" "$STAGE/DEBIAN/md5sums"

# 打包 data.tar.xz / control.tar.xz (root:root 属主)
tar -C "$STAGE/pkg" --owner=0 --group=0 --numeric-owner -cJf "$STAGE/data.tar.xz" .
tar -C "$STAGE/DEBIAN" --owner=0 --group=0 --numeric-owner -cJf "$STAGE/control.tar.xz" .

printf '2.0\n' > "$STAGE/debian-binary"
OUT="$OUTDIR/${PKG}_${VERSION}_${DEBARCH}.deb"
rm -f "$OUT"
(cd "$STAGE" && ar rcD "$OUT" debian-binary control.tar.xz data.tar.xz)

echo "Built: $OUT"
