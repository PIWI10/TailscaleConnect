#!/usr/bin/env bash
# Dans le conteneur : lance l'hôte.   hote.sh <controle: true|false> <accord sur le PC: true|false>
. "${BANC_ENV:-/src/linux/tests/tailscaleconnect/mint/env.sh}"
echo "{\"appareils\":{\"telephone-test\":{\"controle\":$1}},\"accord_sur_le_pc\":$2}" > "$HOME/.config/tailscaleconnect/garde.json"
exec /out/tailscaleconnect-banc up --no-serve --port 17472 --web-dir /src/web >> /out/hote.log 2>&1
