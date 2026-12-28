# Piloté par banc_sessions.sh.
import asyncio, json, os, queue, subprocess, sys, threading, time, urllib.request
from playwright.async_api import async_playwright

BANC, ICI, RACINE, CFG = os.environ["BANC"], os.environ["ICI"], os.environ["RACINE"], os.environ["XDG_CONFIG_HOME"] + "/tailscaleconnect/garde.json"
MINUTE, DEUX = sys.argv[1] == "minute", sys.argv[1] == "deux"      # les trois parties tournent en même temps
PORT, RELAIS = ("17483", "18683") if MINUTE else ("17484", "18684") if DEUX else ("17482", "18682")
URL = f"http://127.0.0.1:{RELAIS}/"
rates = 0
def t(en, fr): return fr if os.environ.get("TSCONNECT_LANGUE") == "fr" else en
DEMANDE, RETIRE, INCONNUE = t("access request", "demande d'accès"), t("removed", "retiré"), t("Unknown", "inconnue")
HISTORIQUE = (t("time is up", "durée écoulée"),) if MINUTE else (t("connected", "connecté"),) if DEUX else \
    (t("no longer on the list", "plus sur la liste"), t("refused on this computer", "refusé sur le PC"), t("everyone disconnected", "tout coupé"))
def dit(quoi, ok, detail=""):
    global rates; rates += not ok
    print(f"  {'ok   ' if ok else 'RATÉ '} {quoi}{f' : {detail}' if detail != '' and not ok else ''}", flush=True)
def tsc(*a):
    r = subprocess.run([BANC, *a], capture_output=True, text=True, timeout=20); return r.stdout + r.stderr
def garde(*a): return tsc(*a, "--port", PORT)
def etat(): return json.loads(garde("garde", "--json")).get("etat", {})
def vu(): return next((v for v in etat().get("vus", []) if v["ip"] == "100.64.0.9"), {})
def ecrire(controle=True): open(CFG, "w").write(json.dumps({"appareils": {"telephone-test": {"controle": controle, "id": "id-tel"}}, "accord_sur_le_pc": True}))
async def jusqua(f, s=8):
    t = time.time()
    while time.time() - t < s:
        if (r := f()): return r
        await asyncio.sleep(0.25)
    return False

bureau = subprocess.Popen(["/usr/bin/python3", "-I", f"{ICI}/faux_bureau.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
file = queue.Queue(); threading.Thread(target=lambda: [file.put(json.loads(l)) for l in bureau.stdout], daemon=True).start()
def clic(a): bureau.stdin.write(f"clic {a}\n"); bureau.stdin.flush()
async def evenement(quoi, titre="", s=8):
    t = time.time()
    while time.time() - t < s:
        try: e = file.get_nowait()
        except queue.Empty: await asyncio.sleep(0.1); continue
        if e["quoi"] == quoi and titre in e.get("titre", ""): return e
    return None

async def main():
    ecrire()
    assert await evenement("pret")
    hote = subprocess.Popen([BANC, "up", "--no-serve", "--port", PORT, "--web-dir", f"{RACINE}/web"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    relais = subprocess.Popen([sys.executable, "-I", f"{ICI}/faux_serve.py", "atelier.exemple.ts.net:7443", "100.64.0.9", RELAIS, PORT], stderr=subprocess.DEVNULL)
    await jusqua(lambda: '"actif":true' in garde("garde", "--json"))
    async with async_playwright() as p:
        nav = await p.chromium.launch(executable_path="/usr/bin/chromium", headless=True, args=["--disable-features=WebRtcHideLocalIpsWithMdns"])
        async def demander():
            """Ouvre la page ; revient quand la notification est là."""
            while not file.empty(): file.get()
            ctx = await nav.new_context(viewport={"width": 960, "height": 600}); pg = await ctx.new_page()
            await pg.add_init_script("const P=RTCPeerConnection;window.__p=[];window.RTCPeerConnection=class extends P{constructor(...a){super(...a);__p.push(this)}}")
            tache = asyncio.ensure_future(pg.goto(URL, timeout=60000)); tache.add_done_callback(lambda t: t.cancelled() or t.exception())
            return ctx, pg, await evenement("affiche", DEMANDE)
        async def ouverte(): return await jusqua(lambda: etat().get("sessions") == 1, 12)
        async def arretee(pg, s=8):
            fini = await jusqua(lambda: etat().get("sessions") == 0, s)
            for _ in range(20):
                try: e = await pg.evaluate("window.__p.some(c => c.connectionState === 'connected')")
                except Exception: e = False
                if not e: return bool(fini)
                await asyncio.sleep(0.3)
            return False

        if DEUX:
            print("Deux appareils en même temps", flush=True)
            def liste(tablette): open(CFG, "w").write(json.dumps({"appareils": {"telephone-test": {"controle": True, "id": "id-tel", "sans_demander": True}, "tablette-test": {"controle": tablette, "id": "id-tab", "sans_demander": True}}}))
            liste(False); await asyncio.sleep(1.3)
            tab = subprocess.Popen([sys.executable, "-I", f"{ICI}/faux_serve.py", "atelier.exemple.ts.net:7443", "100.64.0.10", "18685", PORT], stderr=subprocess.DEVNULL); await asyncio.sleep(0.5)
            la = lambda: sorted(v["nom"] for v in etat().get("vus", []) if v["connecte"])
            async def ecran(url):
                ctx = await nav.new_context(viewport={"width": 960, "height": 600}); pg = await ctx.new_page(); await pg.goto(url, timeout=8000); return ctx
            a = await ecran(URL); dit("celui qui contrôle entre sans rien demander", await jusqua(lambda: la() == ["telephone-test"], 12), etat())
            b = await ecran("http://127.0.0.1:18685/"); dit("celui qui regarde arrive sans l'éjecter", await jusqua(lambda: la() == ["tablette-test", "telephone-test"], 12), etat())
            await asyncio.sleep(4); dit("et ils restent tous les deux", la() == ["tablette-test", "telephone-test"], etat())
            await b.close(); await jusqua(lambda: la() == ["telephone-test"], 20)
            liste(True); await asyncio.sleep(1.3)      # témoin : avec le contrôle, le dernier arrivé prend la place
            b = await ecran("http://127.0.0.1:18685/"); dit("(témoin : avec le contrôle, il prend la place)", await jusqua(lambda: la() == ["tablette-test"], 12), etat())
            await a.close(); await b.close(); tab.terminate()
        elif not MINUTE:
            print("Répondre ailleurs", flush=True)
            ctx, pg, n = await demander()
            dit("la notification propose les quatre réponses", n and n["actions"] == ["accepter", "refuser", "quart", "regarder"], n)
            garde("accepter", "telephone-test"); f = await evenement("fermee", s=4)
            dit("elle se ferme quand on accepte par la commande", f and n and f["n"] == n["n"], f)
            dit("la session s'ouvre", await ouverte())

            print("La session s'arrête", flush=True)
            garde("refuser", "telephone-test"); dit("quand on refuse l'appareil pendant sa session", await arretee(pg))
            await ctx.close(); hote.terminate(); hote.wait(10)      # efface le refus de deux minutes
            hote = subprocess.Popen([BANC, "up", "--no-serve", "--port", PORT, "--web-dir", f"{RACINE}/web"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            await jusqua(lambda: '"actif":true' in garde("garde", "--json"))
            ctx, pg, n = await demander(); clic("accepter"); dit("(« Accepter » ouvre la session)", await ouverte() and not vu().get("limite"))
            r = tsc("retirer", "telephone-test"); dit("quand on le retire de la liste", RETIRE in r and await arretee(pg), r)
            await ctx.close(); ecrire(); await asyncio.sleep(1.3)
            ctx, pg, n = await demander() if vu().get("etat") != "accorde" else (*(await demander_sans(nav)), None)
            if n: garde("accepter", "telephone-test")
            await ouverte(); garde("couper"); dit("quand on coupe tout", await arretee(pg))
            await ctx.close(); hote.terminate(); hote.wait(10)
            hote = subprocess.Popen([BANC, "up", "--no-serve", "--port", PORT, "--web-dir", f"{RACINE}/web"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            await jusqua(lambda: '"actif":true' in garde("garde", "--json"))

            print("Réponses de la notification", flush=True)
            ctx, pg, n = await demander(); clic("regarder"); dit("« Regarder » ouvre la session sans le contrôle", await ouverte() and vu().get("regarder") is True, vu())
            def code(c):
                try: return urllib.request.urlopen(URL + c, timeout=5).status
                except urllib.error.HTTPError as e: return e.code
            dit("presse-papiers refusé, état permis", (code("api/clipboard"), code("api/status")) == (403, 200))
            await ctx.close(); await jusqua(lambda: etat().get("sessions") == 0)
            hote.terminate(); hote.wait(10)
            hote = subprocess.Popen([BANC, "up", "--no-serve", "--port", PORT, "--web-dir", f"{RACINE}/web"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            await jusqua(lambda: '"actif":true' in garde("garde", "--json"))
            ctx, pg, n = await demander(); clic("quart"); await ouverte(); v = vu()
            dit("« 15 min » limite l'accès", v.get("limite") is True and 850 <= v.get("reste_s", 0) <= 900 and v.get("regarder") is False, v)
            await ctx.close(); hote.terminate(); hote.wait(10)
        else:
            print("Accès d'une minute", flush=True)
            dit("durée absurde refusée", "minutes" in garde("accepter", "telephone-test", "--duree", "0") and INCONNUE in garde("accepter", "telephone-test", "--dure", "5"))
            ctx, pg, n = await demander(); t = time.time(); garde("accepter", "telephone-test", "--duree", "1"); await ouverte()
            await asyncio.sleep(50); dit("toujours ouverte après 50 s", etat().get("sessions") == 1)
            fin = await jusqua(lambda: etat().get("sessions") == 0, 15); d = time.time() - t
            dit("la session s'arrête à la fin", fin and 58 <= d <= 66, f"{d:.0f} s")
            n = await evenement("affiche", DEMANDE, 12); dit("la page redemande l'accord, sans rien rouvrir", n is not None and etat().get("sessions") == 0)
            await ctx.close()
        await nav.close()
    h = tsc("historique", "30"); dit("l'historique le raconte", all(x in h for x in HISTORIQUE), h)
    for x in (hote, relais, bureau): x.terminate()
    print(f"{'TOUT PASSE' if not rates else str(rates) + ' RATÉ(S)'}"); sys.exit(rates > 0)

async def demander_sans(nav):
    ctx = await nav.new_context(viewport={"width": 960, "height": 600}); pg = await ctx.new_page()
    await pg.add_init_script("const P=RTCPeerConnection;window.__p=[];window.RTCPeerConnection=class extends P{constructor(...a){super(...a);__p.push(this)}}")
    await pg.goto(URL); return ctx, pg

asyncio.run(main())
