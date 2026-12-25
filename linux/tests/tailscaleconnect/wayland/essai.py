# Pilote le banc GNOME / KDE : mêmes gestes que le banc Linux Mint, par les portails du bureau (capture PipeWire, saisie libei).
import asyncio, json, os, re, subprocess, sys, time
sys.path.insert(0, "/src/linux/tests/tailscaleconnect/mint")
import essai as m
from essai import CADRE, ENVOYER, H, IMAGE, L, SORTIE, AZERTY, PHRASE, dans, dit, hote, np, Image, ouvrir, pret, raccourci, video

BUREAU = os.environ["BUREAU"]


def shell(js):
    """Exécute du JavaScript dans GNOME Shell (mode « unsafe » du banc) : le doigt de la personne devant le PC."""
    r = subprocess.run(["gdbus", "call", "--session", "-d", "org.gnome.Shell", "-o", "/org/gnome/Shell", "-m", "org.gnome.Shell.Eval", js],
                       capture_output=True, text=True, timeout=15).stdout
    return re.sub(r"^\(true, '(.*)'\)\s*$", r"\1", r)


def cliquer(x, y):
    for geste in (f"notify_absolute_motion(t, {x}, {y})", f"notify_absolute_motion(t, {x}, {y})", "notify_button(t, 1, 1)", "notify_button(t, 1, 0)"):
        shell("globalThis.souris ??= global.stage.context.get_backend().get_default_seat().create_virtual_device(0);"
              "const t = imports.gi.GLib.get_monotonic_time(); souris." + geste + "; 1")
        time.sleep(0.12)


def ecran():
    if BUREAU == "gnome":
        dans("gdbus call --session -d org.gnome.Shell.Screenshot -o /org/gnome/Shell/Screenshot -m org.gnome.Shell.Screenshot.Screenshot false false /tmp/e.png")
        return Image.open("/tmp/e.png").convert("RGB")
    import dbus
    lit, ecrit = os.pipe()
    o = dbus.SessionBus().get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2")
    r = o.CaptureActiveScreen({"native-resolution": True}, dbus.types.UnixFd(ecrit), dbus_interface="org.kde.KWin.ScreenShot2")
    os.close(ecrit); d = b""
    while len(d) < int(r["stride"]) * int(r["height"]):
        b = os.read(lit, 1 << 20)
        if not b: break
        d += b
    os.close(lit)
    # QImage::Format : 4 à 6, bleu d'abord (ARGB32) ; 16 à 18, rouge d'abord (RGBA8888).
    ordre = "RGBA" if int(r["format"]) in (16, 17, 18) else "BGRA"
    return Image.frombuffer("RGBA", (int(r["width"]), int(r["height"])), d, "raw", ordre, int(r["stride"]), 1).convert("RGB")


def texte():
    with open("/tmp/texte.txt", encoding="utf-8") as f: return f.read().rstrip("\n")


async def vider(pg):
    for t in ("Control+KeyQ", "Delete", "Control+KeyS"): await pg.keyboard.press(t); await pg.wait_for_timeout(250)      # KeyQ : la lettre A d'un AZERTY
    await pg.wait_for_timeout(400)


async def lire(pg):
    await pg.keyboard.press("Control+KeyS"); await pg.wait_for_timeout(900)
    return texte()


async def partage():
    """Première connexion sous GNOME : la fenêtre de partage du bureau, à valider une fois sur le PC."""
    for _ in range(60):
        r = shell("(() => { const w = global.get_window_actors().map(a => a.meta_window).find(w => /portal/i.test(w.get_wm_class() + w.get_sandboxed_app_id())"
                  " || w.get_title() === 'Remote Desktop'); if (!w) return null; const f = w.get_frame_rect(); return [f.x, f.y, f.width, f.height]; })()")
        if r.startswith("[") and shell("Main.overview.visible") == "false": break
        if r.startswith("["): shell("Main.overview.hide(); 1")
        await asyncio.sleep(0.4)
    else: return dit("la fenêtre de partage de GNOME s'affiche", False, r)
    x, y, l, h = json.loads(r); await asyncio.sleep(1)
    bx, by = x + l * 0.883, y + h * 0.314
    for _ in range(6):      # sans « Allow Remote Interaction », on ne pourrait que regarder
        cliquer(bx, by); await asyncio.sleep(0.8)
        r, v, b = ecran().getpixel((int(bx - l * 0.02), int(by)))
        if b > 180 and r < 120: break
    else: dit("la saisie à distance s'active dans la fenêtre de GNOME", False)
    ecran().save(f"{SORTIE}/partage.png")
    cliquer(x + l * 0.932, y + h * 0.045)
    dit("la fenêtre de partage de GNOME s'affiche et s'accepte", True)


async def sur_pc(nav):
    print("Navigateur d'ordinateur", flush=True)
    if BUREAU == "gnome":      # un vrai PC a déjà un clavier branché
        for etat in (1, 0):
            shell("globalThis.clavier ??= global.stage.context.get_backend().get_default_seat().create_virtual_device(1);"
                  f"clavier.notify_key(imports.gi.GLib.get_monotonic_time(), 42, {etat}); 1")
    hote(True, False); await pret()
    ctx, pg = await ouvrir(nav)
    if BUREAU == "gnome": await partage()
    im = await video(pg)
    if im is None:
        await pg.screenshot(path=f"{SORTIE}/page.png"); ecran().save(f"{SORTIE}/ecran.png")
        return dit("l'image arrive", False)
    await pg.wait_for_timeout(2500); im = await video(pg)
    e = ecran()      # réduite à la fenêtre du navigateur, sans déformation
    dit("l'image arrive, aux proportions de l'écran", im.size[0] >= L and abs(im.size[0] / im.size[1] - e.size[0] / e.size[1]) < 0.02, (im.size, e.size))
    x0, y0, l, h = await pg.evaluate(CADRE)
    vers = lambda x, y: (x0 + x * l / L, y0 + y * h / H)
    await pg.mouse.click(*vers(640, 400)); await pg.wait_for_timeout(500)
    if BUREAU == "gnome":
        pire = 0
        for x, y in ((40, 160), (640, 400), (1200, 700), (333, 517)):
            await pg.mouse.move(*vers(x, y)); await pg.wait_for_timeout(300)
            g = json.loads(shell("global.get_pointer()")); pire = max(pire, abs(g[0] - x), abs(g[1] - y))
        dit("la souris arrive au bon endroit", pire <= 2, f"écart {pire} px")
        await pg.mouse.click(*vers(640, 400))
    await m.taper_en_azerty(pg); await pg.wait_for_timeout(500)
    t = await lire(pg); dit("touches physiques en AZERTY, et Ctrl+S", t == AZERTY, repr(t))
    pire = 999
    for _ in range(4):
        i, v = await video(pg), ecran()
        a, b = (np.asarray(x.resize((L, H)), np.float32) for x in (i, v))
        z = max(np.abs(a[y:y + 200, x:x + 320] - b[y:y + 200, x:x + 320]).mean() for y in range(0, H, 200) for x in range(0, L, 320))
        if z < pire: pire = z; i.save(f"{SORTIE}/recue.png"); v.save(f"{SORTIE}/ecran.png")
        await pg.wait_for_timeout(700)
    dit("fidèle dans les 16 zones", pire < 8, f"pire écart {pire:.1f} sur 255")
    await vider(pg); ecran().save(f"{SORTIE}/vide.png"); t = texte(); dit("Ctrl+A et Suppr", t == "", repr(t))
    c = m.api("/api/clipboard", {"text": "du téléphone : œ 👍"}); await pg.wait_for_timeout(700)
    await pg.evaluate(ENVOYER, raccourci("v")); await pg.wait_for_timeout(500)
    t = await lire(pg); dit("presse-papiers écrit, puis collé", t == "du téléphone : œ 👍", (c[0], t))
    await pg.keyboard.press("Control+KeyQ"); await pg.keyboard.press("Control+KeyX"); await pg.wait_for_timeout(1200)
    c = m.api("/api/clipboard"); dit("presse-papiers du PC lu", "du téléphone : œ 👍" in c[1], c)
    await vider(pg); await ctx.close(); await asyncio.sleep(1.5)


async def sur_telephone(nav):
    print("Téléphone", flush=True)
    ctx, pg = await ouvrir(nav, tactile=True)
    if await video(pg) is None: return dit("l'image arrive sans redemander", False)
    dit("l'image arrive sans redemander", True)
    await pg.wait_for_timeout(1500); await m.taper_au_telephone(ctx, pg); ecran().save(f"{SORTIE}/telephone.png")
    await pg.evaluate(ENVOYER, raccourci("s")); await pg.wait_for_timeout(1000)
    t = texte()
    dit("clavier du téléphone, accents et emoji", t == PHRASE, repr(t))
    await ctx.close(); await asyncio.sleep(1.5)


async def regarder_seulement(nav):
    print("Regarder seulement", flush=True)
    hote(False, False); await pret()
    ctx, pg = await ouvrir(nav)
    if await video(pg) is None: return dit("l'image arrive", False)
    await pg.wait_for_timeout(6000); avant, t0 = ecran(), texte()
    n = await pg.evaluate(ENVOYER, [[7, 6, 0, *b"PIRATE"], *raccourci("a"), *raccourci("s")])
    x0, y0, l, h = await pg.evaluate(CADRE)
    await pg.mouse.click(x0 + l / 3, y0 + h / 3); await pg.keyboard.type("abc"); await pg.keyboard.press("Control+KeyS"); await pg.wait_for_timeout(1500)
    d = (np.abs(np.asarray(ecran(), np.int16) - np.asarray(avant, np.int16)) > 40).mean()
    avant.save(f"{SORTIE}/avant.png"); ecran().save(f"{SORTIE}/apres.png")
    dit("rien ne bouge, rien n'est écrit", n == 7 and texte() == t0 and d < 0.0005, (n, texte() == t0, f"{100 * d:.3f} % de l'écran"))
    c = m.api("/api/clipboard")[0]; dit("presse-papiers refusé", c == 403, c)
    await ctx.close()


async def dans_chromium(nav):
    """Le même texte dans une page de Chromium : il lit le clavier autrement que les applis du bureau."""
    print("Téléphone, dans Chromium", flush=True)
    with open("/tmp/page.html", "w") as f: f.write("<title>essai</title><textarea autofocus style='position:fixed;inset:0;width:100%;height:100%'></textarea><script>onmousedown = e => clic = [e.clientX, e.clientY + outerHeight - innerHeight]</script>")
    c = subprocess.Popen(["chromium", "--no-sandbox", "--ozone-platform=wayland", "--user-data-dir=/tmp/cible", "--no-first-run", "--password-store=basic", "--start-maximized",
                          "--remote-debugging-port=9333", "file:///tmp/page.html"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    hote(True, False); await pret()
    ctx, pg = await ouvrir(nav)
    try:
        if await video(pg) is None: return dit("l'image arrive", False)
        await pg.wait_for_timeout(3500)
        cible = await nav.browser_type.connect_over_cdp("http://127.0.0.1:9333"); page = cible.contexts[0].pages[0]
        x0, y0, l, h = await pg.evaluate(CADRE); await pg.mouse.click(x0 + l * 0.7, y0 + h * 0.6); await pg.wait_for_timeout(700)
        e, c0 = ecran().size, await page.evaluate("typeof clic === 'undefined' ? [-99, -99] : clic")
        if BUREAU == "gnome": c0[1] += 32      # la barre du haut
        dit("le clic tombe au bon endroit", abs(c0[0] - e[0] * 0.7) <= 4 and abs(c0[1] - e[1] * 0.6) <= 4, (c0, [e[0] * 0.7, e[1] * 0.6]))
        await ctx.close(); await asyncio.sleep(1)
        ctx, pg = await ouvrir(nav, tactile=True)
        if await video(pg) is None: return dit("l'image arrive", False)
        await pg.wait_for_timeout(1000)
        await m.taper_au_telephone(ctx, pg); await pg.wait_for_timeout(800); ecran().save(f"{SORTIE}/chromium.png")
        t = await page.evaluate("document.querySelector('textarea').value"); dit("clavier du téléphone, accents et emoji", t == PHRASE, repr(t))
    finally: c.terminate(); await ctx.close()


async def appli(nav):
    """La petite fenêtre : ouverte sur le bureau, pilotée par le visiteur lui-même, à travers la session."""
    print("La petite appli", flush=True)
    dans('''mkdir -p /tmp/appli && bash /src/linux/packaging/tailscaleconnect/installer-appli.sh /tmp/appli && mkdir -p $HOME/.local/share && cp -r /tmp/appli/usr/share/icons $HOME/.local/share/
      printf '#!/bin/sh\\ncase "$1" in garde|accepter|refuser|couper) exec /out/tailscaleconnect-banc "$@" --port 17472 ;; *) exec /out/tailscaleconnect-banc "$@" ;; esac\\n' > /tmp/tsc; chmod +x /tmp/tsc''')
    barre = None
    if BUREAU == "kde":      # la barre de Plasma, qui accueille les icônes
        barre = subprocess.Popen(["plasmashell"], stdout=open(f"{SORTIE}/plasma.log", "w"), stderr=subprocess.STDOUT); await asyncio.sleep(10)
    hote(True, False); await pret()
    ctx, pg = await ouvrir(nav)
    if await video(pg) is None: return dit("l'image arrive", False)
    a = subprocess.Popen(["env", "TAILSCALECONNECT=/tmp/tsc", "/tmp/appli/usr/bin/tailscaleconnect-appli"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    await pg.wait_for_timeout(5000); im = ecran(); im.save(f"{SORTIE}/appli.png"); im.save("/tmp/qr.png")
    q = dans("zbarimg -q --raw /tmp/qr.png").strip(); dit("un lecteur de QR code y lit le lien", q == "https://atelier.exemple.ts.net:7443", q)

    # Les couleurs : l'image reçue doit ressembler à l'écran, et nettement moins à l'écran avec rouge et bleu échangés.
    def moyennes(x): return np.asarray(x.convert("RGB").resize((L, H)), np.float32).reshape(H // 40, 40, L // 40, 40, 3).mean(axis=(1, 3))
    pire, echange = 999, 0
    for _ in range(4):
        r, e = moyennes(await video(pg)), moyennes(ecran()); z = np.abs(r - e).max()
        if z < pire: pire, echange = z, np.abs(r - e[:, :, ::-1]).max()
        await pg.wait_for_timeout(500)
    dit("mêmes couleurs à l'écran et dans l'image reçue", pire < 14 and echange > pire * 2, f"écart {pire:.0f}, rouge et bleu échangés {echange:.0f}")

    async def cliquer_mot(mot):
        i = ecran(); p = m.chercher_texte(i, mot)
        if p is None: i.save(f"{SORTIE}/appli-{mot}.png"); return False
        x0, y0, l, h = await pg.evaluate(CADRE)
        await pg.mouse.click(x0 + int(p[0]) * l / i.size[0], y0 + int(p[1]) * h / i.size[1]); await pg.wait_for_timeout(1500); return True
    ok = await cliquer_mot("Copier"); c = m.api("/api/clipboard"); dit("« Copier le lien » le met dans le presse-papiers", ok and "https://atelier.exemple.ts.net:7443" in c[1], (ok, c))
    def page_ouverte(mot):      # l'onglet choisi est le seul des trois en blanc
        i = ecran()
        for x0, y0, x1, y1 in m.boutons_blancs(i):
            i.crop((x0 + 10, y0 + 2, x1 - 10, y1 - 2)).convert("L").resize(((x1 - x0 - 20) * 4, (y1 - y0 - 4) * 4)).save("/tmp/ocr.png")
            if mot in dans("tesseract /tmp/ocr.png - --psm 7 2>/dev/null"): return True
        return False
    ok = await cliquer_mot("Historique"); ecran().save(f"{SORTIE}/appli-historique.png"); dit("la page Historique s'ouvre", ok and page_ouverte("Historique"), ok)
    ok = await cliquer_mot("Appareils"); ecran().save(f"{SORTIE}/appli-appareils.png"); i = m.lu(ecran()); dit("la page Appareils montre le téléphone", ok and "telephone-test" in i, ok)
    ok = await cliquer_mot("couper"); fini = False
    for _ in range(20):
        await asyncio.sleep(0.4); fini = json.loads(dans("/tmp/tsc garde --json"))["etat"]["sessions"] == 0
        if fini: break
    dit("« Tout couper » ferme la session", ok and fini, (ok, fini)); await ctx.close()
    dit("l'appli tourne toujours", a.poll() is None); ecran().save(f"{SORTIE}/appli-fin.png")
    a.terminate(); s = a.communicate(timeout=10)[0].decode()
    if "Traceback" in s or "Error" in s: dit("sans erreur", False, s[-900:])
    if barre: barre.terminate()


ETAPES = {"pc": sur_pc, "telephone": sur_telephone, "chromium": dans_chromium, "regarder": regarder_seulement, "appli": appli}
asyncio.run(m.principal([ETAPES[e] for e in (os.environ.get("ETAPES") or "pc telephone chromium regarder appli").split()]))
