#!/usr/bin/env bash
# Dans le conteneur, en root : pose le réseau factice, puis lance le bureau et l'essai en simple utilisateur.
set -eu
ip link add tailnet type dummy; ip link set tailnet up
ip addr add 100.64.0.9/24 dev tailnet; ip addr add 100.64.0.1/32 dev tailnet
ip route add default dev tailnet src 100.64.0.9
B=/src/linux/tests/tailscaleconnect
MOI=(setpriv --reuid 1000 --regid 1000 --clear-groups)
"${MOI[@]}" bash $B/mint/bureau.sh &
for _ in $(seq 100); do [ -e /tmp/pret ] && break; sleep 0.3; done
"${MOI[@]}" python3 -I $B/faux_serve.py atelier.exemple.ts.net:7443 100.64.0.9 18672 17472 >/dev/null 2>&1 &
"${MOI[@]}" bash -c '. '$B'/mint/env.sh; exec python3 -I '$B'/mint/essai.py'
