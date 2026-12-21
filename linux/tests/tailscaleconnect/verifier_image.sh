#!/usr/bin/env bash
# TailscaleConnect — l'image reçue est-elle bien celle de l'écran ? Compare, par calcul seulement, une image du
# flux dans Chromium à une capture `grim` prise au même moment : ressemblance (dB), couleurs, sens.
#
#   verifier_image.sh [écran]        LARG / HAUT : taille de la vue ; TSCONNECT_ZERO_COPIE=0 : mémoire partagée
#
# Rien n'est affiché, enregistré ni envoyé : les images restent en mémoire. Nécessite uv, chromium, grim.
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd)
RACINE=$(cd "$ICI/../../.." && pwd)
ECRAN=${1:-$(hyprctl monitors -j | jq -r '.[] | select(.focused) | .name')}
PORT=${PORT:-17452}; RELAIS=$((PORT + 1))
B=$(mktemp -d); mkdir -p "$B/cfg/tailscaleconnect" "$B/state"
echo '{"appareils":{"telephone-test":{"controle":false}},"accord_sur_le_pc":false}' > "$B/cfg/tailscaleconnect/garde.json"
env XDG_CONFIG_HOME="$B/cfg" XDG_STATE_HOME="$B/state" TSCONNECT_BANC_SILENCE=1 TSCONNECT_BANC_WHOIS="100.64.0.9=telephone-test" \
    TSCONNECT_BANC_SELF="atelier|atelier.exemple.ts.net" \
    "${BINAIRE:-$RACINE/linux/build-banc/tailscaleconnect-banc}" up --no-serve --port "$PORT" --web-dir "$RACINE/web" > "$B/hote.log" 2>&1 &
P1=$!
python3 -I "$ICI/faux_serve.py" atelier.exemple.ts.net:7443 100.64.0.9 "$RELAIS" "$PORT" >/dev/null 2>&1 &
P2=$!
trap 'kill $P1 $P2 2>/dev/null || true; grep "tailscaleconnect\] \(image\|capture\)" "$B/hote.log" || true; rm -r "$B"' EXIT
for _ in $(seq 60); do curl -s -o /dev/null --max-time 2 -f "http://127.0.0.1:$RELAIS/" && break; sleep 0.25; done
timeout 50 uv run -q --with playwright --with pillow --with numpy python -I - "http://127.0.0.1:$RELAIS/display/$ECRAN" "$ECRAN" <<'PY'
import asyncio, base64, io, os, subprocess, sys
import numpy as np
from PIL import Image
from playwright.async_api import async_playwright
url, ecran = sys.argv[1:3]
L, H = int(os.environ.get("LARG", 2560)), int(os.environ.get("HAUT", 1600))
IMAGE = """() => { const v = [...document.querySelectorAll('video')].find(v => v.videoWidth > 16);
  if (!v || v.currentTime === 0) return null;
  const c = document.createElement('canvas'); c.width = v.videoWidth; c.height = v.videoHeight;
  c.getContext('2d').drawImage(v, 0, 0); return c.toDataURL('image/png').split(',')[1]; }"""

def ouvrir(o): return Image.open(io.BytesIO(o)).convert("RGB")
def db(a, b): return 10 * np.log10(255**2 / max(np.mean((a - b) ** 2), 1e-6))

async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path="/usr/bin/chromium", headless=True,
                                    args=["--disable-features=WebRtcHideLocalIpsWithMdns"])
        pg = await b.new_page(viewport={"width": L, "height": H})
        await pg.goto(url)
        for _ in range(60):
            if await pg.evaluate(IMAGE): break
            await pg.wait_for_timeout(300)
        await pg.wait_for_timeout(3000)
        meilleur = None
        for _ in range(4):        # l'écran bouge : on garde la paire la plus proche dans le temps
            g = subprocess.run(["grim", "-o", ecran, "-"], capture_output=True, check=True).stdout
            await pg.wait_for_timeout(120)
            r = await pg.evaluate(IMAGE)
            if not r: sys.exit("aucune image reçue")
            recu = ouvrir(base64.b64decode(r))
            vrai = ouvrir(g).resize(recu.size, Image.BILINEAR)
            x, y = np.asarray(recu, np.float32), np.asarray(vrai, np.float32)
            n = (db(x, y), db(x[:, :, ::-1], y), db(x[::-1], y), db(x[:, ::-1], y), x, y)
            if meilleur is None or n[0] > meilleur[0]: meilleur = n
        d, rb, v, h, x, y = meilleur
        biais = np.mean(x - y, axis=(0, 1))
        print(f"{x.shape[1]}x{x.shape[0]} : {d:.1f} dB | rouge/bleu inversés {rb:.1f} | tête en bas {v:.1f} | miroir {h:.1f} | "
              f"écart moyen R {biais[0]:+.1f} V {biais[1]:+.1f} B {biais[2]:+.1f} | contraste {x.std():.0f}/{y.std():.0f}")
        await b.close()
        sys.exit(0 if d > 24 and d > max(v, h) + 3 and d >= rb and abs(biais).max() < 6 else 1)
asyncio.run(main())
PY
