#!/usr/bin/env bash
# Dans le conteneur, en root : réseau factice, bus système, puis le bureau en simple utilisateur.
set -eu
ip link add tailnet type dummy; ip link set tailnet up
ip addr add 100.64.0.9/24 dev tailnet; ip addr add 100.64.0.1/32 dev tailnet
ip route add default dev tailnet src 100.64.0.9
dbus-uuidgen --ensure; mkdir -p /run/dbus
[ -d /run/systemd/seats ] && mv /run/systemd/seats /run/systemd/sieges      # pas de logind ici : GNOME s'en passe s'il le sait
dbus-daemon --system --fork
MOI=(setpriv --reuid 1000 --regid 1000 --clear-groups)
B=/src/linux/tests/tailscaleconnect
"${MOI[@]}" bash $B/wayland/bureau.sh &
for _ in $(seq 100); do [ -e /tmp/pret ] && break; sleep 0.3; done
"${MOI[@]}" python3 -I $B/faux_serve.py atelier.exemple.ts.net:7443 100.64.0.9 18672 17472 >/dev/null 2>&1 &
"${MOI[@]}" env BANC_ENV=$B/wayland/env.sh bash -c '. $BANC_ENV; exec python3 -I '$B'/wayland/essai.py'
