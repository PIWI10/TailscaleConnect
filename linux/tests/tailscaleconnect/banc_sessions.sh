#!/usr/bin/env bash
# TailscaleConnect : une session réelle s'arrête-t-elle quand il faut, et la demande d'accès se comporte-t-elle bien ?
#   banc_sessions.sh          (BANC_LANGUE=fr : en français) après banc_garde.sh, qui compile linux/build-banc. Environ 75 s : trois parties en parallèle, dont un accord d'une minute.
# Réglages, journal et bus D-Bus jetables ; l'écran est lu en mémoire seulement. Nécessite uv, chromium, python-dbus, python-gobject.
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../.." && pwd)
B=$(mktemp -d); trap 'rm -r "$B"' EXIT
export BANC=${BINAIRE:-$RACINE/linux/build-banc/tailscaleconnect-banc} ICI RACINE TSCONNECT_BANC_SANS_BORDURE=1 TSCONNECT_LANGUE="${BANC_LANGUE:-en}"
export TSCONNECT_BANC_WHOIS="100.64.0.9=telephone-test/id-tel,100.64.0.10=tablette-test/id-tab" TSCONNECT_BANC_SELF="atelier|atelier.exemple.ts.net"
# Bus sans aucun service à réveiller (portails, trousseau…).
printf '%s\n' '<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">' \
    '<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>' > "$B/bus.conf"
moitie() {
    mkdir -p "$B/$1/cfg/tailscaleconnect" "$B/$1/state"
    XDG_CONFIG_HOME=$B/$1/cfg XDG_STATE_HOME=$B/$1/state timeout 120 dbus-run-session --config-file="$B/bus.conf" -- \
        uv run -q --with playwright python -I "$ICI/banc_sessions.py" "$1" > "$B/$1.res" 2> "$B/$1.err"
}
moitie reponses & R=$!; moitie minute & M=$!; moitie deux & D=$!
rc=0; wait $R || rc=1; wait $M || rc=1; wait $D || rc=1
cat "$B/reponses.res" "$B/minute.res" "$B/deux.res"
[ $rc = 0 ] || grep -h "Error\|assert" "$B"/*.err | tail -5
exit $rc
