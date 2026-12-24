#!/usr/bin/env bash
# TailscaleConnect : le texte du téléphone, emoji compris, dans Chromium sous Wayland. Bureau sway invisible, à part.
#   banc_chromium.sh [fcitx]      après banc_garde.sh, qui compile linux/build-banc ; « fcitx » : avec une méthode de saisie
# Nécessite sway, chromium, uv et Tailscale connecté (adresse de la vidéo). N'affiche rien et n'écrit pas dans tes fenêtres.
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../.." && pwd); BANC=${BINAIRE:-$RACINE/linux/build-banc/tailscaleconnect-banc}
E=$(mktemp -d); mkdir -p "$E/cfg/tailscaleconnect" "$E/st"; mkdir -m700 "$E/rt"
if ss -ltn | grep -qE '127.0.0.1:(17492|18692|9444) '; then echo "Un port du banc est déjà pris." >&2; exit 1; fi
echo '{"appareils":{"telephone-test":{"controle":true}},"accord_sur_le_pc":false}' > "$E/cfg/tailscaleconnect/garde.json"
echo "<title>essai</title><textarea autofocus style='position:fixed;inset:0;width:100%;height:100%'></textarea>" > "$E/p.html"
IME=""; [[ "${1:-}" = fcitx ]] && IME="exec fcitx5 --disable notificationitem"
cat > "$E/sway.conf" <<FIN
output HEADLESS-1 resolution 1280x800
$IME
exec sleep 1 && chromium --user-data-dir=$E/chr --no-first-run --password-store=basic --ozone-platform=wayland --enable-wayland-ime --remote-debugging-port=9444 file://$E/p.html
exec $BANC up --no-serve --port 17492 --web-dir $RACINE/web > $E/hote.log 2>&1
exec python3 -I $ICI/faux_serve.py atelier.exemple.ts.net:7443 100.64.0.9 18692 17492
FIN
# Bus sans aucun service à réveiller (portails, trousseau…).
printf '%s\n' '<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">' \
    '<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>' > "$E/bus.conf"
env -u HYPRLAND_INSTANCE_SIGNATURE -u WAYLAND_DISPLAY -u DISPLAY -u SWAYSOCK -u DBUS_SESSION_BUS_ADDRESS XDG_RUNTIME_DIR="$E/rt" XDG_CONFIG_HOME="$E/cfg" \
    XDG_STATE_HOME="$E/st" WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman LIBGL_ALWAYS_SOFTWARE=1 \
    TSCONNECT_BANC_CHROMIUM=1 TSCONNECT_BANC_SILENCE=1 TSCONNECT_BANC_WHOIS=100.64.0.9=telephone-test TSCONNECT_BANC_SELF="atelier|atelier.exemple.ts.net" \
    setsid dbus-run-session --config-file="$E/bus.conf" -- sway -c "$E/sway.conf" > "$E/sway.log" 2>&1 &
G=$!
finir() {      # tout ce qui a été lancé ici porte le dossier d'essai ou les ports du banc dans sa ligne de commande
    pkill -f -- "$E" || true; pkill -f -- "--port 17492" || true; pkill -f -- "18692 17492" || true
    kill -- "-$G" 2>/dev/null || true
    sleep 0.7; rm -r "${E:?}" 2>/dev/null || true
}
trap finir EXIT
for _ in $(seq 60); do ss -ltn | grep -q '127.0.0.1:9444 ' && ss -ltn | grep -q '127.0.0.1:17492 ' && break; sleep 0.25; done; sleep 2
timeout 45 uv run -q --with playwright python -I - <<'PY'
import sys
from playwright.sync_api import sync_playwright
rates = 0
def texte(t): b = t.encode(); return [7, len(b) & 255, len(b) >> 8, *b]
with sync_playwright() as p:
    nav = p.chromium.launch(executable_path="/usr/bin/chromium", headless=True, args=["--disable-features=WebRtcHideLocalIpsWithMdns"])
    g = nav.new_page(viewport={"width": 1280, "height": 800})
    g.add_init_script("window.__c=[];const o=RTCPeerConnection.prototype.createDataChannel;RTCPeerConnection.prototype.createDataChannel=function(...a){const c=o.apply(this,a);window.__c.push(c);return c}")
    g.goto("http://127.0.0.1:18692/"); g.wait_for_function("window.__c.some(c=>c.readyState==='open')", timeout=20000)
    c = p.chromium.connect_over_cdp("http://127.0.0.1:9444").contexts[0].pages[0]
    for t in ("a👍b✅c", "cœur Ç 👍", "😀😀 fin", "👨‍👩‍👧 ok", "👍🏽!", "Ça va, œuf à 25€ bonjour 👍 ✅ fin 🎉"):
        c.evaluate("document.querySelector('textarea').value=''")
        g.evaluate("(m)=>window.__c.find(c=>c.readyState==='open').send(new Uint8Array(m))", texte(t)); g.wait_for_timeout(900)
        v = c.evaluate("document.querySelector('textarea').value"); rates += v != t
        print("  ok   " if v == t else "  RATÉ ", t, "" if v == t else repr(v), flush=True)
sys.exit(rates > 0)
PY
