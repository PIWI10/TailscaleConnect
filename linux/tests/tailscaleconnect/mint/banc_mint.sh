#!/usr/bin/env bash
# TailscaleConnect : essai complet sur Linux Mint 22 / Cinnamon (X11), dans un conteneur sans écran.
#   banc_mint.sh [dossier de sortie]      DEJA=1 : reprendre le programme déjà compilé dans ce dossier
# Nécessite docker. Tout reste dans le conteneur, navigateur compris, sans réseau : ni le bureau, ni le clavier, ni le
# tailnet de ce PC ne sont touchés. Les deux adresses 100.64.0.x sont factices : l'hôte refuse la vidéo hors de cette plage.
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../../.." && pwd)
SORTIE=$(realpath -m "${1:-$(mktemp -d)}"); mkdir -p "$SORTIE"
docker build -q -t tsc-mint -f "$ICI/Dockerfile" "$ICI/.." >/dev/null
MONTE=(--rm --init -v "$RACINE:/src:ro" -v "$SORTIE:/out")
[[ -n "${DEJA:-}" ]] || docker run "${MONTE[@]}" --user 1000:1000 -e HOME=/tmp -e VERSION tsc-mint bash /src/linux/tests/tailscaleconnect/mint/compiler.sh
timeout -k 5 300 docker run "${MONTE[@]}" --network none --cap-add NET_ADMIN --security-opt seccomp=unconfined --shm-size 1g tsc-mint bash /src/linux/tests/tailscaleconnect/mint/dedans.sh
