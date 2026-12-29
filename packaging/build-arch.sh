#!/usr/bin/env bash
# 构建 Arch Linux 包 (需要 base-devel + fakeroot，仅能在 Arch 上运行)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/dist"

# makepkg 注入的 CFLAGS 中 -ffile-prefix-map=$srcdir 不处理带空格的路径
# （例如 "Default Project"），所以统一复制到无空格的临时目录里打包。
BUILD="$(mktemp -d "${TMPDIR:-/tmp}/sowon-arch.XXXXXX")"
trap 'rm -rf "$BUILD"' EXIT

tar -C "$ROOT" \
    --exclude=.git --exclude=./build --exclude=./dist \
    --exclude=./packaging/arch/src --exclude=./packaging/arch/pkg \
    -cf - . | tar -C "$BUILD" -xf -

cd "$BUILD/packaging/arch"
PKGDEST="$ROOT/dist" makepkg -f "$@"
