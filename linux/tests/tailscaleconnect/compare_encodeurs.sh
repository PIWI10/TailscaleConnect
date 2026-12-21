#!/usr/bin/env bash
# TailscaleConnect — banc de performance : un flux réel à travers le binaire de banc, avec l'encodeur choisi.
#
#   linux/tests/tailscaleconnect/compare_encodeurs.sh <nvenc|vaapi> [durée s]
#   LARG / HAUT : taille de la vue ; ECRAN : écran à diffuser (ex. TAILSCALECONNECT-BANC) ; BINAIRE : autre tailscaleconnect-banc
#
# Mesure la charge processeur de l'hôte ET de Hyprland (c'est lui qui recopie l'écran), le type de
# capture (shm = recopie en mémoire processeur, dmabuf = image partagée), les images par seconde reçues.
# Lance un hôte de banc sur 127.0.0.1:17442 ; n'envoie aucune entrée clavier ou souris.
set -euo pipefail
MODE=$1; DUREE=${2:-15}
ICI=$(cd "$(dirname "$0")" && pwd)
RACINE=$(cd "$ICI/../../.." && pwd)
B=$(mktemp -d)
mkdir -p "$B/cfg/tailscaleconnect" "$B/state"
printf '%s\n' '{ "appareils": { "telephone-test": { "controle": false } }, "accord_sur_le_pc": false }' > "$B/cfg/tailscaleconnect/garde.json"
EXTRA=(TSCONNECT_ENCODEUR="$MODE")
[ "$MODE" = vaapi ] && EXTRA+=(LIBVA_DRIVER_NAME=iHD)

env XDG_CONFIG_HOME="$B/cfg" XDG_STATE_HOME="$B/state" TSCONNECT_BANC_SILENCE=1 \
    TSCONNECT_BANC_WHOIS="100.64.0.9=telephone-test" "${EXTRA[@]}" \
    "${BINAIRE:-$RACINE/linux/build-banc/tailscaleconnect-banc}" up --no-serve --port 17442 --web-dir "$RACINE/web" > "$B/hote.log" 2>&1 &
HOTE=$!
AUTORITE=$(tailscale status --json | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["Self"]["DNSName"].rstrip("."))'):7443
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.9 18602 17442 >/dev/null 2>&1 &
RELAIS=$!
trap 'kill $HOTE $RELAIS 2>/dev/null || true; wait $HOTE 2>/dev/null || true; cp "$B/hote.log" "${TMPDIR:-/tmp}/tailscaleconnect-banc-$MODE.log" 2>/dev/null; rm -rf "$B"' EXIT
sleep 3

H=$(pgrep -x Hyprland | head -1)
ticks() { awk '{print $14+$15}' "/proc/$1/stat"; }
( cd "$B" && timeout 150 uv run -q --with playwright python -I "$ICI/mesure_flux.py" \
    "http://127.0.0.1:18602/${ECRAN:+display/$ECRAN}" $((DUREE + 6)) "$B/m.json" > "$B/m.out" 2>&1 ) &
NAV=$!
for _ in $(seq 80); do grep -q '"connected"' <(curl -s -H "X-TailRemote-Local: $(cat "$B/cfg/tailremote/local.key" 2>/dev/null)" http://127.0.0.1:17442/api/status 2>/dev/null) && break; sleep 0.5; done
sleep 4
h0=$(ticks "$H"); l0=$(ticks "$HOTE")
sleep "$DUREE"
h1=$(ticks "$H"); l1=$(ticks "$HOTE")
ETAT=$(curl -s -H "X-TailRemote-Local: $(cat "$B/cfg/tailremote/local.key")" http://127.0.0.1:17442/api/status |
       python3 -I -c 'import json,sys;s=json.load(sys.stdin)["sessions"];print("%s %s %sx%s" % (s[0]["encoder"], s[0]["capture"], s[0]["width"], s[0]["height"]) if s else "aucune session")')
wait $NAV || true
python3 -I - "$B/m.json" "$MODE" "$ETAT" $(( (l1 - l0) / DUREE )) $(( (h1 - h0) / DUREE )) <<'EOF'
import json, sys
f, mode, etat, cpu_l, cpu_h = sys.argv[1:6]
try:
    r = json.load(open(f)).get("resume", {})
except Exception:
    r = {}
print(f"{mode:6} | {etat:26} | hôte {cpu_l:>4} % | Hyprland {cpu_h:>4} % | {r.get('images_par_s')} i/s | "
      f"{r.get('debit_Mbit_s')} Mbit/s | décodage {r.get('decodage_ms')} ms | perdues {r.get('images_perdues')}")
EOF
