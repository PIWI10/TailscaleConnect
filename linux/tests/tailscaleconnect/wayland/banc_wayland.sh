#!/usr/bin/env bash
# TailscaleConnect : essai sur GNOME ou KDE (Wayland), sans écran, dans un conteneur isolé.
#   banc_wayland.sh gnome|kde [dossier de sortie]      ETAPES="pc appli" : seulement ces étapes (pc d'abord : il accorde le partage)
#        après banc_garde.sh, qui compile linux/build-banc
# Nécessite docker. Sans réseau : ni le bureau, ni le clavier, ni le tailnet de ce PC ne sont touchés.
set -euo pipefail
[[ "${1:-}" =~ ^(gnome|kde)$ ]] || { sed -n 2,5p "$0"; exit 2; }
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../../.." && pwd)
SORTIE=$(realpath -m "${2:-$(mktemp -d)}"); mkdir -p "$SORTIE"
docker build -q -t tsc-wayland -f "$ICI/Dockerfile" "$ICI/.." >/dev/null
cp "${BINAIRE:-$RACINE/linux/build-banc/tailscaleconnect-banc}" "$SORTIE/tailscaleconnect-banc"
CARTE=()
if [[ "$1" = kde ]]; then      # KWin plante à la capture sans carte graphique : on lui prête un nœud de calcul (Intel ou AMD), sans affichage
    for d in /sys/class/drm/renderD*; do
        case "$(basename "$(readlink "$d/device/driver")")" in i915|xe|amdgpu) CARTE=(--device "/dev/dri/$(basename "$d")"); break ;; esac
    done
fi
timeout -k 5 300 docker run --rm --init --network none --cap-add NET_ADMIN --shm-size 1g "${CARTE[@]}" -e BUREAU="$1" -e ETAPES \
    -v "$RACINE:/src:ro" -v "$SORTIE:/out" tsc-wayland bash /src/linux/tests/tailscaleconnect/wayland/dedans.sh
