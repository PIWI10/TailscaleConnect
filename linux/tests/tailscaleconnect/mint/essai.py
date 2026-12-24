# Pilote le banc Linux Mint : dans le conteneur, un Chromium sans fenêtre joue le PC puis le téléphone, et l'effet est relu dans Cinnamon.
import asyncio, base64, io, json, re, socket, subprocess, sys, time, urllib.error, urllib.request
import numpy as np
from PIL import Image
from playwright.async_api import async_playwright

ICI, URL, SORTIE = "/src/linux/tests/tailscaleconnect/mint", "http://127.0.0.1:18672/", "/out"
L, H = 1280, 800
ROUGE = (0xE5, 0x48, 0x4D)
rates = 0

ESPION = """(() => { window.__canaux = []; const O = RTCPeerConnection.prototype.createDataChannel;
  RTCPeerConnection.prototype.createDataChannel = function (...a) { const c = O.apply(this, a); window.__canaux.push(c); return c; };
  const P = window.RTCPeerConnection; window.RTCPeerConnection = class extends P { constructor(...a) { super(...a);
    this.addEventListener('datachannel', (e) => window.__canaux.push(e.channel)); } }; })();"""
IMAGE = """() => { const v = [...document.querySelectorAll('video')].find(v => v.videoWidth > 16); if (!v || v.currentTime === 0) return null;
  const c = document.createElement('canvas'); c.width = v.videoWidth; c.height = v.videoHeight; c.getContext('2d').drawImage(v, 0, 0);
  return c.toDataURL('image/png').split(',')[1]; }"""
CADRE = """() => { const v = [...document.querySelectorAll('video')].find(v => v.videoWidth > 16), r = v.getBoundingClientRect();
  const e = Math.min(r.width / v.videoWidth, r.height / v.videoHeight), l = v.videoWidth * e, h = v.videoHeight * e;
  return [r.x + (r.width - l) / 2, r.y + (r.height - h) / 2, l, h]; }"""


def dit(quoi, ok, detail=""):
    global rates
    rates += not ok
    print(f"  {'ok   ' if ok else 'RATÉ '} {quoi}{' : ' + str(detail) if detail != '' and (not ok or detail) else ''}", flush=True)


def dans(cmd, entree=None, texte=True):
    r = subprocess.run(["bash", "-c", cmd], input=entree, capture_output=True, timeout=25)
    return r.stdout.decode("utf-8", "replace") if texte else r.stdout


def ecran(): return Image.open(io.BytesIO(dans("import -window root png:-", texte=False))).convert("RGB")


en_marche = None


def arreter():
    if not en_marche or en_marche.poll() is not None: return
    t = time.time(); en_marche.terminate()
    try: en_marche.wait(15)
    except subprocess.TimeoutExpired: en_marche.kill(); en_marche.wait()
    if time.time() - t > 5: dit("l'hôte s'arrête vite", False, f"{time.time() - t:.0f} s")


def hote(controle, accord):
    global en_marche
    arreter()
    en_marche = subprocess.Popen(["bash", f"{ICI}/hote.sh", json.dumps(controle), json.dumps(accord)])


def api(chemin, corps=None):
    q = urllib.request.Request(URL.rstrip("/") + chemin, data=None if corps is None else json.dumps(corps).encode(),
                               headers={"Content-Type": "application/json", "Origin": URL.rstrip("/")})
    try:
        with urllib.request.urlopen(q, timeout=10) as r: return r.status, r.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()
    except OSError as e: return 0, str(e)


async def pret():      # sans passer par l'API : elle attendrait l'accord
    for _ in range(80):
        try: socket.create_connection(("127.0.0.1", 17472), 1).close(); break
        except OSError: await asyncio.sleep(0.25)
    await asyncio.sleep(0.5)


def au_premier_plan(classe="xed"):
    dans(f"xdotool windowactivate --sync $(xdotool search --onlyvisible --class {classe} | tail -1)")


def vider(): au_premier_plan(); dans("xdotool key ctrl+a key Delete; sleep 0.2")


def lire():
    au_premier_plan()
    dans("printf VIDE | xclip -selection clipboard >/dev/null 2>&1; sleep 0.2; xdotool key ctrl+a key ctrl+c; sleep 0.3")
    return dans("timeout 3 xclip -selection clipboard -o")


async def video(pg, essais=80):
    for _ in range(essais):
        try: i = await pg.evaluate(IMAGE)
        except Exception: i = None      # page en cours de chargement
        if i: return Image.open(io.BytesIO(base64.b64decode(i))).convert("RGB")
        await pg.wait_for_timeout(250)
    return None


def bords_rouges(im):
    a = np.asarray(im, np.int16)
    lignes = [a[1, 100:-100], a[-2, 100:-100], a[100:-100, 1], a[100:-100, -2]]
    return sum(np.abs(x - ROUGE).max(axis=1).mean() < 40 for x in lignes)


async def ouvrir(nav, tactile=False, attendre=True):
    ctx = await nav.new_context(**({"viewport": {"width": 412, "height": 915}, "has_touch": True, "is_mobile": True, "device_scale_factor": 2,
                                    "user_agent": "Mozilla/5.0 (Linux; Android 15; Pixel) AppleWebKit/537.36 Chrome/140.0 Mobile Safari/537.36"}
                                   if tactile else {"viewport": {"width": L, "height": H}}))
    pg = await ctx.new_page()
    await pg.add_init_script(ESPION)
    pg.on("pageerror", lambda e: dit("page sans erreur", False, e))
    aller = asyncio.ensure_future(pg.goto(URL, timeout=60000))      # la page elle-même attend l'accord
    aller.add_done_callback(lambda t: t.cancelled() or t.exception())
    if attendre: await aller
    return ctx, pg


AZERTY = "azerty éèçà A @€ 1 ê"


async def taper_en_azerty(pg):
    k = pg.keyboard
    for t in ("KeyQ KeyW KeyE KeyR KeyT KeyY Space Digit2 Digit7 Digit9 Digit0 Space Shift+KeyQ Space AltRight+Digit0 AltRight+KeyE Space "
              "Shift+Digit1 Space BracketLeft KeyE").split():
        await k.press(t); await pg.wait_for_timeout(40)


async def sur_pc(nav):
    print("Navigateur d'ordinateur", flush=True)
    hote(True, False); await pret()
    ctx, pg = await ouvrir(nav)
    im = await video(pg)
    dit("l'image arrive", im is not None)
    if im is None: await pg.screenshot(path=f"{SORTIE}/page.png"); return
    dit("à la taille de l'écran", im.size == (L, H), im.size)
    await pg.wait_for_timeout(2500)
    pire = moyen = 999
    for _ in range(4):      # une notification peut s'effacer entre les deux photos : on garde la meilleure paire
        i, v = await video(pg), ecran()
        a, b = (np.asarray(x.resize((L, H)), np.float32) for x in (i, v))
        zones = [np.abs(a[y:y + 200, x:x + 320] - b[y:y + 200, x:x + 320]).mean() for y in range(0, H, 200) for x in range(0, L, 320)]
        if max(zones) < pire: pire, moyen, im, vrai = max(zones), np.mean(zones), i, v
        await pg.wait_for_timeout(700)
    im.save(f"{SORTIE}/recue.png"); vrai.save(f"{SORTIE}/ecran.png")
    dit("fidèle dans les 16 zones", pire < 8, f"écart moyen {moyen:.1f}, pire {pire:.1f} sur 255")
    dit("cadre rouge sur les 4 bords pendant la session", bords_rouges(vrai) == 4, bords_rouges(vrai))

    x0, y0, l, h = await pg.evaluate(CADRE)
    vers = lambda x, y: (x0 + x * l / L, y0 + y * h / H)
    pire = 0
    for x, y in ((40, 60), (640, 400), (1200, 700), (333, 517)):
        await pg.mouse.move(*vers(x, y)); await pg.wait_for_timeout(250)
        g = dict(re.findall(r"(X|Y)=(\d+)", dans("xdotool getmouselocation --shell")))
        pire = max(pire, abs(int(g["X"]) - x), abs(int(g["Y"]) - y))
    dit("la souris arrive au bon endroit", pire <= 2, f"écart {pire} px")

    vider()
    geo = dict(re.findall(r"(X|Y|WIDTH|HEIGHT)=(\d+)", dans("xdotool search --onlyvisible --class xed getwindowgeometry --shell %@ | tail -7")))
    cx, cy = int(geo["X"]) + int(geo["WIDTH"]) // 2, int(geo["Y"]) + int(geo["HEIGHT"]) // 2
    await pg.mouse.click(*vers(cx, cy)); await pg.wait_for_timeout(300)
    await taper_en_azerty(pg)
    await pg.wait_for_timeout(500)
    t = lire(); dit("touches physiques en AZERTY", t == AZERTY, repr(t))

    dans("printf 'depuis Mint : é €' | xclip -selection clipboard >/dev/null 2>&1"); await pg.wait_for_timeout(1200)
    c = api("/api/clipboard"); dit("presse-papiers du PC lu", c[0] == 200 and json.loads(c[1]).get("text") == "depuis Mint : é €", c)
    c = api("/api/clipboard", {"text": "depuis le téléphone : œ 👍"}); await pg.wait_for_timeout(500)
    t = dans("timeout 3 xclip -selection clipboard -o"); dit("presse-papiers du PC écrit", t == "depuis le téléphone : œ 👍", (c[0], t))

    vider(); dans("seq 1 300 | xclip -selection clipboard >/dev/null 2>&1; xdotool key ctrl+v key ctrl+Home; sleep 0.5")
    avant = np.asarray(ecran(), np.int16)
    await pg.mouse.move(*vers(cx, cy)); await pg.mouse.wheel(0, 600); await pg.wait_for_timeout(900)
    d = (np.abs(np.asarray(ecran(), np.int16) - avant)[int(geo["Y"]) + 90:cy + 100, int(geo["X"]):cx] > 40).mean()
    dit("la molette fait défiler", d > 0.002, f"{100 * d:.2f} % de l'image change")
    await ctx.close(); await asyncio.sleep(3)
    dit("cadre rouge retiré à la fin", bords_rouges(ecran()) == 0, bords_rouges(ecran()))


PHRASE = "Ça va, œuf à 25€ bonjour 👍 ✅ fin"


async def taper_au_telephone(ctx, pg):
    if not await pg.locator("#dockKeyboard").is_visible(): await pg.evaluate("document.getElementById('revealBar').click()")
    await pg.wait_for_timeout(500)
    await pg.locator("#dockKeyboard").tap(timeout=5000); await pg.wait_for_timeout(400)
    dit("le bouton ouvre le clavier", await pg.evaluate("document.activeElement?.id") == "softKeyboard")
    cdp = await ctx.new_cdp_session(pg)
    for mot in ("Ça va,", "œuf", "à", "25€"):      # comme un clavier Android : le mot se compose, puis se valide
        for n in range(1, len(mot) + 1):
            await cdp.send("Input.imeSetComposition", {"text": mot[:n], "selectionStart": n, "selectionEnd": n}); await pg.wait_for_timeout(35)
        await cdp.send("Input.insertText", {"text": mot}); await cdp.send("Input.insertText", {"text": " "}); await pg.wait_for_timeout(60)
    for mot in ("bonjoir", "bonjour"):             # correction automatique
        await cdp.send("Input.imeSetComposition", {"text": mot, "selectionStart": 7, "selectionEnd": 7}); await pg.wait_for_timeout(80)
    await cdp.send("Input.insertText", {"text": "bonjour"})
    await cdp.send("Input.insertText", {"text": " 👍 ✅ fin"}); await pg.wait_for_timeout(1200)


async def sur_telephone(nav):
    print("Téléphone")
    vider()
    ctx, pg = await ouvrir(nav, tactile=True)
    if await video(pg) is None: return dit("l'image arrive", False)
    await pg.wait_for_timeout(1000)
    au_premier_plan()
    await taper_au_telephone(ctx, pg)
    t = lire(); dit("clavier du téléphone, accents et emoji", t == PHRASE, repr(t))
    au_premier_plan(); await pg.evaluate(ENVOYER, [*frappe("End"), *raccourci("a"), *frappe("Delete")]); await pg.wait_for_timeout(500)
    t = lire(); dit("Ctrl+A du téléphone (la lettre, pas la place de la touche)", t == "VIDE", repr(t))
    await ctx.close(); await asyncio.sleep(1)


def frappe(code):
    return [[op, 0, 0, len(code), *code.encode()] for op in (5, 6)]


def raccourci(lettre):
    """Ctrl + lettre, comme le clavier du téléphone : Ctrl enfoncé, la lettre par son nom (0x70), Ctrl relâché."""
    ctrl = [*b"ControlLeft"]
    return [[5, 0, 0, len(ctrl), *ctrl], [0x70, 1, 0, ord(lettre)], [6, 0, 0, len(ctrl), *ctrl]]


ENVOYER = """(m) => { const c = window.__canaux.find(c => c.readyState === 'open'); if (!c) return 0;
  for (const o of m) c.send(new Uint8Array(o)); return m.length; }"""


async def regarder_seulement(nav):
    print("Regarder seulement")
    def texte(op, t): b = t.encode(); return [op, len(b) & 255, len(b) >> 8, *b]
    messages = [texte(0x07, "PIRATE"), texte(0x70, "a"), texte(0x07, "encore")]
    for controle in (True, False):      # d'abord avec le droit : la preuve que ces messages agissent
        hote(controle, False); await pret(); vider()
        ctx, pg = await ouvrir(nav)
        if await video(pg) is None: dit("l'image arrive", False); await ctx.close(); continue
        await pg.wait_for_timeout(800); au_premier_plan()
        n = await pg.evaluate(ENVOYER, messages[:1] if controle else messages)
        if not controle:
            x0, y0, l, h = await pg.evaluate(CADRE); p = dans("xdotool getmouselocation")
            await pg.mouse.move(x0 + l / 3, y0 + h / 3); await pg.mouse.click(x0 + l / 3, y0 + h / 3); await pg.keyboard.type("abc")
            await pg.wait_for_timeout(500); dit("la souris ne bouge pas", dans("xdotool getmouselocation") == p)
        await pg.wait_for_timeout(600); t = lire()
        if controle: dit("témoin : avec le droit, le message écrit", n == 1 and t == "PIRATE", (n, t))
        else:
            dit("rien n'est écrit", n == 3 and "VIDE" == t, (n, t))
            dit("presse-papiers refusé", api("/api/clipboard")[0] == 403, api("/api/clipboard")[0])
        await ctx.close(); await asyncio.sleep(1)


async def regarder(nav):
    """La commande « regarder » : une fenêtre à part, sans couper celui qui pilote, et qui n'envoie rien."""
    print("tailscaleconnect regarder", flush=True)
    hote(True, False); await pret(); vider()
    ctx, pg = await ouvrir(nav); await video(pg); await pg.wait_for_timeout(1000)
    r = subprocess.Popen(["/out/tailscaleconnect-banc", "regarder", URL], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    for _ in range(40):
        await asyncio.sleep(0.5); f = dans("xdotool search --onlyvisible --class chrom | tail -1").strip()
        if f: break
    dit("la fenêtre s'ouvre", bool(f))
    if f:
        await asyncio.sleep(5); im = ecran(); im.save(f"{SORTIE}/regarder.png")
        g = dict(re.findall(r"(X|Y|WIDTH|HEIGHT)=(\d+)", dans(f"xdotool getwindowgeometry --shell {f}"))); x, y, l, h = (int(g[k]) for k in ("X", "Y", "WIDTH", "HEIGHT"))
        dit("elle montre l'écran", np.asarray(im.crop((x + 20, y + 60, x + l - 20, y + h - 20)).convert("L"), np.float32).std() > 15)
        dans(f"xdotool windowactivate --sync {f}; xdotool mousemove {x + l // 2} {y + h // 2} click 1; xdotool type --delay 40 PIRATE; sleep 0.5")
        t0 = await pg.evaluate("document.querySelector('video').currentTime"); dans("xdotool mousemove_relative 5 5"); await pg.wait_for_timeout(1200)
        dit("celui qui pilote reste connecté", await pg.evaluate("document.querySelector('video').currentTime") > t0)
        dans(f"xdotool windowclose {f}"); await asyncio.sleep(1); t = lire(); dit("rien n'est tapé sur le PC regardé", t == "VIDE", repr(t))
    r.terminate(); s = r.communicate(timeout=10)[0].decode()
    if not f: print(s[-600:])
    await ctx.close()


async def demande_affichee(nav, image):
    """Ouvre la page et attend la notification ; renvoie le masque de ce qui a changé à l'écran."""
    hote(True, True); await pret(); await asyncio.sleep(1)
    avant = ecran()
    ctx, pg = await ouvrir(nav, attendre=False); await asyncio.sleep(9)
    im = ecran(); im.save(f"{SORTIE}/{image}")
    d = np.abs(np.asarray(im, np.int16) - np.asarray(avant, np.int16)).max(axis=2) > 24
    d[:, :10] = d[:, -10:] = False
    return ctx, pg, d[:760]


def lu(im):
    """Le texte visible à l'écran, relu dans l'image."""
    im.convert("L").resize((L * 3, H * 3)).save("/tmp/ocr.png")
    return dans("tesseract /tmp/ocr.png - --psm 11 2>/dev/null")


async def accord(nav):
    print("Accord sur le PC, par la notification de Cinnamon", flush=True)
    ctx, pg, d = await demande_affichee(nav, "demande.png")
    dit("rien n'est servi avant l'accord", pg.url == "about:blank", pg.url)
    ys, xs = np.nonzero(d); dit("une notification s'affiche", xs.size > 3000, xs.size)
    if xs.size:      # « Accepter » est le premier bouton, dans le bas à gauche de la notification
        x1, x2, y2 = np.percentile(xs, 1), np.percentile(xs, 99), np.percentile(ys, 99)
        dans(f"xdotool mousemove {int(x1 + (x2 - x1) * .18)} {int(y2 - 18)}; sleep 0.4; import -window root /out/demande2.png; xdotool click 1")
        await asyncio.sleep(3)
        dit("« Accepter » ouvre la session", await video(pg, 40) is not None)
        ecran().save(f"{SORTIE}/acceptee.png")
    await ctx.close(); await asyncio.sleep(8)
    ctx, pg, d = await demande_affichee(nav, "demande3.png")
    dans("xdotool mousemove 100 700"); await asyncio.sleep(0.5)      # Cinnamon garde une notification tant que la souris est dessus
    avant = lu(ecran())
    r = dans("/out/tailscaleconnect-banc accepter telephone-test --duree 15 --port 17472"); await asyncio.sleep(2.5)
    im = ecran(); im.save(f"{SORTIE}/repondue.png")
    dit("répondu par la commande : la demande disparaît", "Refuser" in avant and "15 min" in r and "Refuser" not in lu(im), (r, "Refuser" in avant))
    dit("et la session s'ouvre", await video(pg, 40) is not None)
    await ctx.close()


def boutons_blancs(im):
    """Les rectangles des boutons pleins (blancs) : le lecteur de texte les saute quand ils sont entourés de noir."""
    m = np.asarray(im.convert("L"))[::4, ::4] > 215; vu = np.zeros_like(m); out = []
    for y, x in zip(*np.nonzero(m)):
        if vu[y, x]: continue
        pile, xs, ys = [(y, x)], [], []; vu[y, x] = True
        while pile:
            j, i = pile.pop(); xs.append(i); ys.append(j)
            for b, a in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                if 0 <= b < m.shape[0] and 0 <= a < m.shape[1] and m[b, a] and not vu[b, a]: vu[b, a] = True; pile.append((b, a))
        l, h = (max(xs) - min(xs) + 1) * 4, (max(ys) - min(ys) + 1) * 4
        if l > 60 and 20 <= h <= 44: out.append((min(xs) * 4, min(ys) * 4, min(xs) * 4 + l, min(ys) * 4 + h))
    return out


def chercher_texte(im, mot):
    """Position d'un mot dans l'image, ou None."""
    for x0, y0, x1, y1 in boutons_blancs(im):
        im.crop((x0 + 10, y0 + 2, x1 - 10, y1 - 2)).convert("L").resize(((x1 - x0 - 20) * 4, (y1 - y0 - 4) * 4)).save("/tmp/ocr.png")
        if mot.lower() in dans("tesseract /tmp/ocr.png - --psm 7 2>/dev/null").lower(): return (x0 + x1) // 2, (y0 + y1) // 2
    im.convert("L").resize((im.size[0] * 3, im.size[1] * 3)).save("/tmp/ocr.png")
    for mode in (11, 12, 6):
        for l in dans(f"tesseract /tmp/ocr.png - --psm {mode} -c tessedit_create_tsv=1 2>/dev/null").splitlines()[1:]:
            c = l.split("\t")
            if len(c) > 11 and c[11].strip(" \"'").lower() == mot.lower(): return (int(c[6]) + int(c[8]) // 2) // 3, (int(c[7]) + int(c[9]) // 2) // 3
    return None


def cliquer_dans(fenetre, mot, decalage=0):
    """Clique sur un bouton de cette fenêtre, trouvé par son texte, comme une personne."""
    dans(f"xdotool windowactivate --sync {fenetre}; sleep 0.4")
    g = dict(re.findall(r"(X|Y|WIDTH|HEIGHT)=(\d+)", dans(f"xdotool getwindowgeometry --shell {fenetre}"))); x, y, l, h = (int(g[k]) for k in ("X", "Y", "WIDTH", "HEIGHT"))
    p = chercher_texte(ecran().crop((x, y, x + l, min(H, y + h))), mot)
    if p: dans(f"xdotool mousemove {x + p[0] + decalage} {y + p[1]} sleep 0.2 click 1 sleep 0.5 mousemove 1270 700")
    return p is not None


async def appli(nav):
    print("La petite appli : fenêtre, QR code, icône", flush=True)
    dans('''mkdir -p /tmp/appli && bash /src/linux/packaging/tailscaleconnect/installer-appli.sh /tmp/appli && mkdir -p $HOME/.local/share && cp -r /tmp/appli/usr/share/icons $HOME/.local/share/
      printf '#!/bin/sh\ncase "$1" in garde|accepter|refuser|couper) exec /out/tailscaleconnect-banc "$@" --port 17472 ;; *) exec /out/tailscaleconnect-banc "$@" ;; esac\n' > /tmp/tsc; chmod +x /tmp/tsc''')
    hote(True, True); await pret(); await asyncio.sleep(1)
    a = subprocess.Popen(["env", "TAILSCALECONNECT=/tmp/tsc", "/tmp/appli/usr/bin/tailscaleconnect-appli"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    for _ in range(40):
        await asyncio.sleep(0.5); f = dans("xdotool search --onlyvisible --class tailscaleconnect | tail -1").strip()
        if f: break
    await asyncio.sleep(3); im = ecran(); im.save(f"{SORTIE}/appli.png")
    dit("la fenêtre s'ouvre", bool(f))
    im.save("/tmp/qr.png"); q = dans("zbarimg -q --raw /tmp/qr.png").strip(); dit("un lecteur de QR code y lit le lien", q == "https://atelier.exemple.ts.net:7443", q)
    ok = cliquer_dans(f, "Copier"); await asyncio.sleep(0.6)
    t = dans("timeout 3 xclip -selection clipboard -o"); dit("« Copier le lien » le met dans le presse-papiers", ok and t == "https://atelier.exemple.ts.net:7443", (ok, t))
    ctx, pg = await ouvrir(nav, attendre=False); await asyncio.sleep(7)
    ecran().save(f"{SORTIE}/appli-demande.png")
    ok = cliquer_dans(f, "Sans", -115);      # « 1 h » est juste à gauche de « Sans limite »
    await asyncio.sleep(0.6); ok = cliquer_dans(f, "Accepter") and ok
    dit("« 1 h » puis « Accepter » ouvrent la session", await video(pg, 60) is not None and ok, ok)
    e = json.loads(dans("/tmp/tsc garde --json")); v = next((v for v in e["etat"]["vus"] if v["etat"] == "accorde"), {}); dit("pour la durée choisie", v.get("limite") is True and 3400 < v.get("reste_s", 0) <= 3600, v)
    await asyncio.sleep(3); ecran().save(f"{SORTIE}/appli-session.png")
    ok = cliquer_dans(f, "couper"); await asyncio.sleep(3)
    dit("« Tout couper » ferme la session", ok and json.loads(dans("/tmp/tsc garde --json"))["etat"]["sessions"] == 0)
    dans(f"xdotool windowactivate --sync {f} key --clearmodifiers alt+F4"); await asyncio.sleep(1.5)
    dit("fermer la fenêtre garde l'icône", a.poll() is None and not dans("xdotool search --onlyvisible --class tailscaleconnect").strip()); ecran().save(f"{SORTIE}/appli-icone.png")
    a.terminate(); s = a.communicate(timeout=10)[0].decode()
    if "Traceback" in s: dit("sans erreur", False, s[-900:])
    await ctx.close()


async def principal(etapes=(sur_pc, sur_telephone, regarder_seulement, regarder, appli, accord)):
    async with async_playwright() as p:
        nav = await p.chromium.launch(executable_path="/usr/bin/chromium", headless=True, args=["--no-sandbox", "--disable-features=WebRtcHideLocalIpsWithMdns"])
        for etape in etapes:
            try: await etape(nav)
            except Exception as e: dit(etape.__name__, False, f"{type(e).__name__} {e}")
            for c in nav.contexts: await c.close()
            await asyncio.sleep(1)
        await nav.close()
    arreter()
    print(f"\n{'TOUT PASSE' if not rates else str(rates) + ' RATÉ(S)'}   images : {SORTIE}")
    sys.exit(rates > 0)

if __name__ == "__main__": asyncio.run(principal())
