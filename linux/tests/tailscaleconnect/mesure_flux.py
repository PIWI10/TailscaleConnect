# TailscaleConnect — mesure d'un flux réel : ouvre le visualiseur dans Chromium sans affichage (via un
# relais faux_serve.py), attend la vidéo, puis relève les statistiques WebRTC du navigateur.
#
#   python3 -I mesure_flux.py <url du relais> <durée s> <sortie.json>   (LARG / HAUT : taille de la vue)
#
# Nécessite playwright (uv run --with playwright) et /usr/bin/chromium. N'envoie aucune entrée.
import asyncio, json, os, sys, time
from playwright.async_api import async_playwright

URL, DUREE, SORTIE = sys.argv[1], int(sys.argv[2]), sys.argv[3]
LARG, HAUT = int(os.environ.get("LARG", "2560")), int(os.environ.get("HAUT", "1600"))

ESPION = """
(() => {
  const Orig = window.RTCPeerConnection;
  window.__pcs = [];
  window.RTCPeerConnection = function(...a) { const pc = new Orig(...a); window.__pcs.push(pc); return pc; };
  window.RTCPeerConnection.prototype = Orig.prototype;
})();
"""

STATS = """
async () => {
  const pc = window.__pcs[window.__pcs.length - 1];
  if (!pc) return null;
  const r = await pc.getStats();
  const out = {state: pc.connectionState};
  r.forEach(s => {
    if (s.type === 'inbound-rtp' && s.kind === 'video') {
      Object.assign(out, {framesDecoded: s.framesDecoded, framesDropped: s.framesDropped,
        width: s.frameWidth, height: s.frameHeight, bytes: s.bytesReceived, decodeTime: s.totalDecodeTime,
        jbDelay: s.jitterBufferDelay, jbEmitted: s.jitterBufferEmittedCount, codecId: s.codecId});
    }
  });
  r.forEach(s => { if (s.type === 'codec' && s.id === out.codecId) out.codec = s.mimeType; });
  return out;
}
"""


async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path="/usr/bin/chromium", headless=True,
                                    args=["--disable-features=WebRtcHideLocalIpsWithMdns"]
                                    # SANS_BAC=1 : dans un conteneur, où Chromium tourne en root (banc Headscale)
                                    + (["--no-sandbox"] if os.environ.get("SANS_BAC") else []))
        pg = await b.new_page(viewport={"width": LARG, "height": HAUT})
        await pg.add_init_script(ESPION)
        await pg.goto(URL)
        t0 = time.time()
        while time.time() - t0 < 40:
            st = await pg.evaluate(STATS)
            if st and st.get("framesDecoded"):
                break
            await pg.wait_for_timeout(500)
        await pg.wait_for_timeout(3000)
        a = await pg.evaluate(STATS); w0 = time.time()
        await pg.wait_for_timeout(DUREE * 1000)
        z = await pg.evaluate(STATS); w1 = time.time()
        res = {"debut": a, "fin": z}
        if a and z and a.get("framesDecoded") is not None and z.get("framesDecoded") is not None:
            dt = w1 - w0
            n = z["framesDecoded"] - a["framesDecoded"]
            em = (z.get("jbEmitted") or 0) - (a.get("jbEmitted") or 0)
            res["resume"] = {
                "duree_s": round(dt, 1),
                "images_par_s": round(n / dt, 1),
                "debit_Mbit_s": round((z["bytes"] - a["bytes"]) * 8 / dt / 1e6, 2),
                "decodage_ms": round(1000 * (z["decodeTime"] - a["decodeTime"]) / max(n, 1), 2),
                "tampon_gigue_ms": round(1000 * (z["jbDelay"] - a["jbDelay"]) / max(em, 1), 1),
                "images_perdues": (z.get("framesDropped") or 0) - (a.get("framesDropped") or 0),
                "codec": z.get("codec"),
                "resolution": f'{z.get("width")}x{z.get("height")}',
            }
        with open(SORTIE, "w") as f:
            json.dump(res, f, indent=1, ensure_ascii=False)
        print(json.dumps(res.get("resume") or res, ensure_ascii=False))
        await b.close()

asyncio.run(main())
