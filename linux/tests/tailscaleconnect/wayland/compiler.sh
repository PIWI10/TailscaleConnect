#!/usr/bin/env bash
# Compile le programme de banc dans l'image du banc, pour une machine qui n'est pas sous Arch.   compiler.sh <dossier de sortie>
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../../.." && pwd); SORTIE=$(realpath "$1")
docker build -q -t tsc-wayland -f "$ICI/Dockerfile" "$ICI/.." >/dev/null
docker run --rm -v "$RACINE:/src:ro" -v "$SORTIE:/out" tsc-wayland bash -ec '
  pacman -Sy --noconfirm --needed base-devel cmake ninja wayland-protocols openssl libxtst libxdamage libxrandr >/dev/null
  cp -r /src /tmp/s; cmake -S /tmp/s/linux -B /tmp/b -G Ninja -DCMAKE_BUILD_TYPE=Release -DTSCONNECT_BANC_ESSAI=ON >/dev/null
  cmake --build /tmp/b --target tailremote >/dev/null; cp /tmp/b/tailscaleconnect-banc /out/binaire; chmod 755 /out/binaire'
