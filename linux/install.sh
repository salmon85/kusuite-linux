#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$root/build"
prefix="${HOME}/.local"

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C "$build"

install -Dm755 "$build/kusuite" "$prefix/bin/kusuite"
install -Dm644 "$root/linux/kusuite.svg" "$prefix/share/icons/hicolor/scalable/apps/kusuite.svg"
install -Dm644 "$root/linux/kusuite.desktop" \
    "$prefix/share/applications/kusuite.desktop"

echo "installed $prefix/bin/kusuite"
echo "desktop entry: $prefix/share/applications/kusuite.desktop"
