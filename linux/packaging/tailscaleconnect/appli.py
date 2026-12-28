#!/usr/bin/python3 -I
# TailscaleConnect : la petite fenêtre et l'icône près de l'horloge, pour les bureaux sans le widget d'Omarchy (Linux Mint, KDE, GNOME…).
# Elle ne décide de rien : elle lit et lance les commandes `tailscaleconnect`, toujours en listes d'arguments, jamais par un shell.
#   appli.py              ouvre la fenêtre        --arriere-plan   seulement l'icône, et démarre le bureau à distance (ouverture de session)
import json, os, re, sys
from datetime import datetime

import gi
gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GdkPixbuf, Gio, GLib, Gtk, Pango

ICI = os.path.dirname(os.path.realpath(__file__))
CMD = os.environ.get("TAILSCALECONNECT", "tailscaleconnect")
MENU = os.path.join(ICI, "menu.sh")
NOM = re.compile(r"^[A-Za-z0-9._][A-Za-z0-9._-]{0,62}$")
URL = re.compile(r"^https://[A-Za-z0-9.-]{1,253}:7443$")
MOIS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")


def en_francais(env=os.environ):
    """La règle de tsc_langue.c : TSCONNECT_LANGUE, puis LC_ALL, LC_MESSAGES, LANG, et LANGUAGE devant eux sauf en locale C."""
    locale = next((env[v] for v in ("LC_ALL", "LC_MESSAGES", "LANG") if env.get(v)), "")
    choix = env.get("TSCONNECT_LANGUE") or (env.get("LANGUAGE") if locale and not re.match(r"(C|POSIX)(\.|$)", locale) else "") or locale
    return re.match(r"fr([_.@:-]|$)", choix, re.I) is not None


FR = en_francais()
def t(en, fr): return fr if FR else en


AUTO = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "autostart", "tailscaleconnect.desktop")

STYLE = b"""
window.tsc { background: #131316; }
.tsc * { font-family: "Adwaita Sans", "Inter", "Ubuntu", "Noto Sans", sans-serif; color: rgba(255,255,255,.92); text-shadow: none; -gtk-icon-shadow: none; }
.tsc .fond { background-image: linear-gradient(160deg, rgba(255,255,255,.10), rgba(255,255,255,.015) 38%, rgba(0,0,0,.25)); }
.tsc .fond.session { background-image: linear-gradient(200deg, rgba(229,72,77,.30), rgba(255,255,255,.015) 45%, rgba(0,0,0,.25)); }
.tsc .carte { background: rgba(255,255,255,.05); border: 1px solid rgba(255,255,255,.09); border-radius: 18px; padding: 14px; }
.tsc .demande { background: rgba(240,180,90,.09); border-color: rgba(240,180,90,.38); }
.tsc .rouge { border-color: rgba(229,72,77,.45); }
.tsc .ligne { background: rgba(255,255,255,.045); border: 1px solid rgba(255,255,255,.08); border-radius: 14px; padding: 7px 8px 7px 13px; }
.tsc .ligne.ok { border-color: rgba(92,207,153,.38); }
.tsc .titre { font-size: 16px; font-weight: 600; color: white; }
.tsc .petit { font-size: 12px; color: rgba(255,255,255,.60); }
.tsc .vert { color: #5ccf99; } .tsc .ambre { color: #f6cf8f; font-weight: 600; } .tsc .alerte { color: #ff9a9c; }
.tsc .section { font-size: 11px; font-weight: 600; letter-spacing: 1.5px; color: rgba(255,255,255,.45); }
.tsc .qr { background: white; border-radius: 16px; }
.tsc button { background: rgba(255,255,255,.06); border: 1px solid rgba(255,255,255,.12); border-radius: 999px; box-shadow: none; padding: 5px 13px; min-height: 20px; outline-color: rgba(255,255,255,.5); }
.tsc .demande button { padding: 5px 6px; }
.tsc button label { font-size: 12px; font-weight: 600; }
.tsc button:hover { background: rgba(255,255,255,.13); }
.tsc button:disabled { opacity: .45; }
.tsc button.plein, .tsc button.plein:hover { background: rgba(255,255,255,.94); }
.tsc button.plein label { color: #141416; }
.tsc button.danger { background: rgba(229,72,77,.18); border-color: rgba(229,72,77,.55); } .tsc button.danger label { color: #ff9a9c; }
.tsc switch { background: rgba(255,255,255,.10); border: 1px solid rgba(255,255,255,.14); border-radius: 999px; }
.tsc switch:checked { background: rgba(92,207,153,.45); border-color: rgba(92,207,153,.6); }
.tsc switch slider { background: white; border: none; border-radius: 999px; min-width: 20px; min-height: 20px; }
.tsc switch image { color: transparent; }
.tsc scrollbar { background: transparent; } .tsc headerbar { background: #1a1a1e; border: none; box-shadow: none; min-height: 38px; } .tsc headerbar .title { font-size: 13px; } .tsc headerbar button.titlebutton { padding: 2px; min-height: 18px; min-width: 18px; }
"""


def lancer(args, fini=None):
    """Lance une commande sans bloquer la fenêtre ; fini(code, sortie, erreur)."""
    try:
        p = Gio.Subprocess.new(args, Gio.SubprocessFlags.STDOUT_PIPE | Gio.SubprocessFlags.STDERR_PIPE)
    except GLib.Error as e:
        message = e.message      # « e » n'existe plus une fois sorti d'ici
        if fini: GLib.idle_add(lambda: fini(127, "", message) and False)
        return

    def suite(proc, res):
        try: _, sortie, erreur = proc.communicate_utf8_finish(res)
        except GLib.Error as e: sortie, erreur = "", e.message
        if fini: fini(proc.get_exit_status() if proc.get_if_exited() else 1, sortie or "", erreur or "")
    p.communicate_utf8_async(None, None, suite)


def lire(texte):
    try: d = json.loads(texte)
    except ValueError: return {}
    return d if isinstance(d, dict) else {}


def liste(d, cle, n): return [x for x in d.get(cle, []) if isinstance(x, dict)][:n] if isinstance(d.get(cle), list) else []
def duree(m): return f"{m // 60} h" + (f" {m % 60:02d}" if m % 60 else "") if m >= 60 else f"{m} min"


def etiquette(texte="", *classes, gauche=True, retour=False):
    e = Gtk.Label(label=texte, xalign=0 if gauche else 0.5)
    e.set_ellipsize(Pango.EllipsizeMode.NONE if retour else Pango.EllipsizeMode.END)
    e.set_line_wrap(retour)
    if not retour: e.set_max_width_chars(36)      # un nom trop long se coupe, il n'élargit pas la fenêtre
    for c in classes: e.get_style_context().add_class(c)
    return e


def bouton(texte, action, *classes):
    b = Gtk.Button(label=texte)
    b.connect("clicked", lambda _: action())
    for c in classes: b.get_style_context().add_class(c)
    return b


def boite(vertical=True, espace=8, *classes):
    b = Gtk.Box(orientation=Gtk.Orientation.VERTICAL if vertical else Gtk.Orientation.HORIZONTAL, spacing=espace)
    for c in classes: b.get_style_context().add_class(c)
    return b


def ranger(b, *elements, etirer=()):
    for e in elements: b.pack_start(e, e in etirer, e in etirer or not isinstance(e, Gtk.Switch), 0)
    return b


class QR(Gtk.Box):
    """Noir sur blanc, quatre modules de marge : ce qu'exigent les lecteurs. Dessiné à la main : cairo pour Python n'est pas partout."""
    COTE = 200

    def __init__(self):
        super().__init__(halign=Gtk.Align.CENTER)
        self.get_style_context().add_class("qr"); self.set_size_request(self.COTE, self.COTE)
        self.image = Gtk.Image(); self.pack_start(self.image, True, True, 0)

    def montrer(self, n, modules):
        if not n: return self.image.clear()
        m = max(1, self.COTE // (n + 8)); cote = m * n
        lignes = [b"".join((b"\x0d\x0d\x10" if v == "1" else b"\xff\xff\xff") * m for v in modules[i:i + n]) * m for i in range(0, n * n, n)]
        self.image.set_from_pixbuf(GdkPixbuf.Pixbuf.new_from_bytes(GLib.Bytes.new(b"".join(lignes)), GdkPixbuf.Colorspace.RGB, False, 8, cote, cote, cote * 3))


class Fenetre(Gtk.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="TailscaleConnect", resizable=False, icon_name="tailscaleconnect")
        self.app = app
        self.get_style_context().add_class("tsc")
        self.set_default_size(400, -1)
        barre = Gtk.HeaderBar(title="TailscaleConnect", show_close_button=True)
        self.set_titlebar(barre); barre.show()
        self.fond = boite(True, 12, "fond"); self.fond.set_border_width(0)
        corps = boite(True, 12); corps.set_border_width(16); corps.set_size_request(384, -1)
        self.fond.pack_start(corps, True, True, 0); self.add(self.fond)

        # Marche / arrêt
        self.carte = boite(True, 12, "carte")
        self.etat = etiquette("", "petit")
        self.marche = Gtk.Switch(valign=Gtk.Align.CENTER); self.marche.get_accessible().set_name(t("Remote desktop", "Bureau à distance"))
        self.marche_id = self.marche.connect("notify::active", self.basculer)
        titres = ranger(boite(True, 2), etiquette(t("Remote desktop", "Bureau à distance"), "titre"), self.etat)
        ranger(self.carte, ranger(boite(False, 12), titres, self.marche, etirer=(titres,)))
        self.demandes, self.connectes = boite(True, 8), boite(True, 4)
        self.couper = bouton(t("Disconnect everyone", "Tout couper"), lambda: app.agir([CMD, "couper"]), "danger")
        ranger(self.carte, self.demandes, self.connectes, self.couper)
        corps.pack_start(self.carte, False, False, 0)

        # Pages
        onglets = boite(False, 6); onglets.set_homogeneous(True); self.pages = Gtk.Stack(vhomogeneous=False, transition_type=Gtk.StackTransitionType.CROSSFADE, transition_duration=120)
        self.onglets = {}
        for cle, nom in (("lien", t("Connect", "Se connecter")), ("appareils", t("Devices", "Appareils")), ("historique", t("History", "Historique"))):
            self.onglets[cle] = b = bouton(nom, lambda c=cle: self.aller(c)); onglets.pack_start(b, True, True, 0)
        corps.pack_start(onglets, False, False, 0); corps.pack_start(self.pages, True, True, 0)

        page = boite(True, 12)
        self.qr = QR(); self.adresse = etiquette("", "titre", gauche=False); self.adresse.set_ellipsize(Pango.EllipsizeMode.MIDDLE); self.adresse.set_selectable(True); self.adresse.set_can_focus(False)
        self.copier = bouton(t("Copy the link", "Copier le lien"), self.copier_lien, "plein")
        self.aide = etiquette("", "petit", gauche=False, retour=True); self.aide.set_justify(Gtk.Justification.CENTER); self.aide.set_max_width_chars(44)
        self.demarrage = Gtk.Switch(valign=Gtk.Align.CENTER); self.demarrage.get_accessible().set_name(t("Start at login", "Lancer au démarrage"))
        self.demarrage.set_active(os.path.exists(AUTO)); self.demarrage.connect("notify::active", lambda s, _: app.demarrage(s.get_active()))
        titre = etiquette(t("Start at login", "Lancer au démarrage"), "petit")
        ranger(page, self.qr, self.adresse, self.copier, self.aide, ranger(boite(False, 12), titre, self.demarrage, etirer=(titre,)))
        self.pages.add_named(page, "lien")
        self.listes = {}
        for cle in ("appareils", "historique"):
            self.listes[cle] = boite(True, 7)
            d = Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER, propagate_natural_height=True, max_content_height=380, min_content_height=120)
            d.add(self.listes[cle]); self.pages.add_named(d, cle)
        self.erreur = etiquette("", "alerte", retour=True); self.erreur.set_max_width_chars(44); corps.pack_start(self.erreur, False, False, 0)
        self.ouvert, self.minutes, self.vu = "", {}, {}
        self.fond.show_all()
        for w in (self.demandes, self.connectes, self.couper, self.erreur): w.set_no_show_all(True); w.hide()
        self.aller("lien")
        self.connect("delete-event", lambda *_: self.hide_on_delete() if app.icone else False)
        self.connect("map", lambda _: (app.relire(), app.lire_lien(), self.aller(self.pages.get_visible_child_name())))
        self.connect("key-press-event", lambda _, e: self.close() if e.keyval == Gdk.KEY_Escape else False)

    # ------------------------------------------------------------------ gestes
    def aller(self, cle):
        for c, b in self.onglets.items():
            (b.get_style_context().add_class if c == cle else b.get_style_context().remove_class)("plein")
        self.pages.set_visible_child_name(cle)
        if cle == "appareils": self.app.lire_appareils()
        if cle == "historique": self.app.lire_historique()

    def basculer(self, s, _):
        s.set_sensitive(False)
        self.app.agir([MENU, "lancer"] if s.get_active() else ["systemctl", "--user", "stop", "tailscaleconnect"])

    def copier_lien(self):
        if not self.app.url: return
        Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD).set_text(self.app.url, -1)
        self.copier.set_label(t("Link copied", "Lien copié")); GLib.timeout_add(1500, lambda: self.copier.set_label(t("Copy the link", "Copier le lien")))

    def vider(self, b):
        for e in b.get_children(): b.remove(e)

    # --------------------------------------------------------------- affichage
    def montrer_etat(self):
        a = self.app
        n = len(a.droits)
        if not a.actif: texte = t("Off", "Arrêté")
        elif a.sessions: texte = t("1 open session", "1 session en cours") if a.sessions == 1 else t(f"{a.sessions} open sessions", f"{a.sessions} sessions en cours")
        elif not n: texte = t("Ready  ·  no device allowed yet", "Prêt  ·  aucun appareil autorisé")
        else: texte = t("Ready  ·  1 allowed device", "Prêt  ·  1 appareil autorisé") if n == 1 else t(f"Ready  ·  {n} allowed devices", f"Prêt  ·  {n} appareils autorisés")
        self.etat.set_text(texte)
        for w, c, v in ((self.fond, "session", a.sessions), (self.carte, "rouge", a.sessions), (self.etat, "alerte", a.sessions)):
            (w.get_style_context().add_class if v else w.get_style_context().remove_class)(c)
        with self.marche.handler_block(self.marche_id): self.marche.set_active(a.actif); self.marche.set_state(a.actif)
        self.marche.set_sensitive(not a.occupe)
        cle = json.dumps([a.vus, a.droits, self.minutes])
        if self.vu.get("etat") != cle:
            self.vu["etat"] = cle; self.vider(self.demandes); self.vider(self.connectes)
            for v in a.vus:
                if v["etat"] == "en_attente": self.demandes.pack_start(self.demande(v), False, False, 0)
                if v["connecte"]:
                    nom, reste = v["nom"], max(1, -(-v["reste_s"] // 60))
                    if a.droits.get(nom.lower()) and not v["regarder"]: ligne = t(f"{nom} controls this computer", f"{nom} voit et contrôle ce PC")
                    else: ligne = t(f"{nom} is watching this computer", f"{nom} regarde ce PC")
                    if v["limite"]: ligne += t(f"  ·  {reste} min left", f"  ·  encore {reste} min")
                    self.connectes.pack_start(etiquette("●  " + ligne, "petit", "alerte"), False, False, 0)
            for b in (self.demandes, self.connectes):
                b.set_visible(bool(b.get_children()))
                for e in b.get_children(): e.show_all()
        self.couper.set_visible(a.sessions > 0)
        self.erreur.set_text(a.erreur); self.erreur.set_visible(bool(a.erreur))

    def demande(self, v):
        nom, controle = v["nom"], self.app.droits.get(v["nom"].lower(), False)
        choix = self.minutes.get(nom, 0)
        c = boite(True, 8, "carte", "demande")
        temps, rep = boite(False, 6), boite(False, 6); temps.set_homogeneous(True); rep.set_homogeneous(True)

        def choisir(m): self.minutes[nom] = m; self.montrer_etat()
        for m, mot in ((15, "15 min"), (60, "1 h"), (0, t("This time", "Cette fois")), (-1, t("Always", "Toujours"))): temps.pack_start(bouton(mot, lambda m=m: choisir(m), *(["plein"] if m == choix else [])), True, True, 0)

        def accepter(regarder):
            a = [CMD, "accepter", nom] + (["--toujours"] if choix < 0 else ["--duree", str(choix)] if choix else []) + (["--regarder"] if regarder else [])
            self.minutes.pop(nom, None); self.app.agir(a)
        ranger(rep, bouton(t("Refuse", "Refuser"), lambda: self.app.agir([CMD, "refuser", nom])))
        if controle and choix >= 0: ranger(rep, bouton(t("Watch", "Regarder"), lambda: accepter(True)))
        ranger(rep, bouton(t("Accept", "Accepter"), lambda: accepter(False), "plein"))
        for b in rep.get_children(): rep.child_set_property(b, "expand", True)
        veut = t(f"{v['ip']} wants to see and control this computer", f"{v['ip']} veut voir et contrôler ce PC") if controle else \
            t(f"{v['ip']} wants to see this computer", f"{v['ip']} veut voir ce PC")
        return ranger(c, etiquette(nom, "ambre"), etiquette(veut, "petit"), temps, rep)

    def montrer_lien(self):
        a = self.app
        self.qr.montrer(a.qr[0], a.qr[1]); self.qr.set_visible(bool(a.url)); self.copier.set_visible(bool(a.url)); self.copier.set_sensitive(bool(a.url))
        self.adresse.set_text(a.url[8:] if a.url else t("No link yet", "Pas encore de lien"))
        self.aide.set_text((t("Scan this code with your phone, or open the link. The device must be on your Tailscale and allowed under “Devices”.",
                              "Scanne ce code avec ton téléphone, ou ouvre le lien. L'appareil doit être sur ton Tailscale et dans « Appareils ».")
                            if a.actif else t("Turn the remote desktop on for this link to answer.", "Allume le bureau à distance pour que ce lien réponde.")) if a.url else a.raison)

    def montrer_appareils(self):
        b = self.listes["appareils"]; cle = json.dumps([self.app.appareils, self.ouvert])
        if self.vu.get("appareils") == cle: return
        self.vu["appareils"] = cle; self.vider(b)
        ranger(b, etiquette(t("WHO CAN CONNECT TO THIS COMPUTER", "QUI PEUT SE CONNECTER À CE PC"), "section"))
        if not self.app.appareils: ranger(b, etiquette(t("No device found. Is Tailscale connected?", "Aucun appareil trouvé. Tailscale est-il connecté ?"), "petit"))
        for d in self.app.appareils:
            nom, ok = d["nom"], d["autorise"]
            if ok: droits = (t("Sees and controls", "Voit et contrôle") if d["controle"] else t("Watches only", "Regarde seulement")) + \
                (t("  ·  without asking", "  ·  sans demander") if d["sans_demander"] else "") + ("" if d["connu"] else t("  ·  no longer on the tailnet", "  ·  plus sur le tailnet"))
            else: droits = d["ip"] + ("" if d["en_ligne"] else t("  ·  offline", "  ·  hors ligne"))
            textes = ranger(boite(True, 1), etiquette(nom), etiquette(droits, *(["petit", "vert"] if ok else ["petit"])))
            haut = boite(False, 8)

            def ouvrir(n=nom): self.ouvert = "" if self.ouvert == n else n; self.montrer_appareils()
            changer = bouton(t("Cancel", "Annuler") if self.ouvert == nom else t("Change", "Changer") if ok else t("Allow", "Autoriser"), ouvrir); changer.set_valign(Gtk.Align.CENTER)
            ranger(haut, textes, changer, etirer=(textes,))
            l = ranger(boite(True, 8, "ligne", *(["ok"] if ok else [])), haut)
            if self.ouvert == nom:      # le choix des droits sert de confirmation
                r = boite(False, 6); r.set_homogeneous(True)

                def faire(a): self.ouvert = ""; self.app.agir(a)
                r.pack_start(bouton(t("Control", "Contrôler"), lambda n=nom: faire([CMD, "autoriser", n]), *(["plein"] if ok and d["controle"] else [])), True, True, 0)
                r.pack_start(bouton(t("Watch", "Regarder"), lambda n=nom: faire([CMD, "autoriser", n, "--regarder"]), *(["plein"] if ok and not d["controle"] else [])), True, True, 0)
                if ok: r.pack_start(bouton(t("Remove", "Retirer"), lambda n=nom: faire([CMD, "retirer", n]), "danger"), True, True, 0)
                ranger(l, r)
                if ok and not nom.lower().startswith("lan-"):      # faut-il l'accepter sur ce PC quand il se connecte ?
                    r = boite(False, 6); r.set_homogeneous(True)
                    for mot, c, actif in ((t("Ask me", "Demander l'accord"), "demander", not d["sans_demander"]), (t("Always accept", "Toujours accepter"), "toujours", d["sans_demander"])):
                        r.pack_start(bouton(mot, lambda n=nom, c=c: faire([CMD, c, n]), *(["plein"] if actif else [])), True, True, 0)
                    ranger(l, r)
            ranger(b, l)
        b.show_all()

    def montrer_historique(self):
        b = self.listes["historique"]; self.vider(b)
        ranger(b, etiquette(t("LATEST CONNECTIONS AND REFUSALS", "DERNIÈRES CONNEXIONS ET REFUS"), "section"))
        if not self.app.faits: ranger(b, etiquette(t("Nothing yet.", "Rien pour l'instant."), "petit"))
        jour = datetime.now().strftime("%Y-%m-%d")
        for f in self.app.faits:
            q = f["quand"]; mois = min(max(int(q[5:7]), 1), 12)
            heure = q[11:16] if q[:10] == jour else t(f"{MOIS[mois - 1]} {int(q[8:10])}  {q[11:16]}", f"{q[8:10]}/{q[5:7]}  {q[11:16]}")
            fait = f["texte"] + (t(" right now", " en ce moment") if f["en_cours"] else "") + (f" {duree(round(f['duree_s'] / 60)) if f['duree_s'] >= 60 else str(f['duree_s']) + ' s'}" if f["duree_s"] >= 0 else "")
            if f["fois"] > 1: fait += t(f"  ·  {f['fois']} times", f"  ·  {f['fois']} fois")
            textes = ranger(boite(True, 1), etiquette(f["appareil"]), etiquette(fait, "petit"))
            ranger(b, ranger(boite(False, 10), etiquette("●", {"session": "vert", "refus": "ambre", "alerte": "alerte"}.get(f["genre"], "petit")), textes, etiquette(heure, "petit"), etirer=(textes,)))
        b.show_all()


class Appli(Gtk.Application):
    def __init__(self):
        super().__init__(application_id="io.github.PIWI10.TailscaleConnect", flags=Gio.ApplicationFlags.HANDLES_COMMAND_LINE)
        self.actif, self.occupe, self.sessions, self.droits, self.vus = False, False, 0, {}, []
        self.url, self.qr, self.raison, self.appareils, self.faits, self.erreur = "", (0, ""), "", [], [], ""
        self.fenetre = self.icone = self.poser = None
        self.lecture = False

    def do_startup(self):
        Gtk.Application.do_startup(self)
        Gtk.Settings.get_default().set_property("gtk-application-prefer-dark-theme", True)
        css = Gtk.CssProvider(); css.load_from_data(STYLE)
        Gtk.StyleContext.add_provider_for_screen(Gdk.Screen.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)
        self.creer_icone()
        self.fenetre = Fenetre(self)
        if self.icone: self.hold()
        self.tours = 0
        GLib.timeout_add_seconds(2, self.battre)

    def do_command_line(self, ligne):
        args = ligne.get_arguments()[1:]
        if "--arriere-plan" in args: self.agir([MENU, "lancer"])
        if "--arriere-plan" not in args or not self.icone: self.fenetre.present()
        self.relire()
        return 0

    # -------------------------------------------------- icône près de l'horloge
    def creer_icone(self):
        """Mint a la sienne (XApp) ; KDE et les autres, celle d'Ayatana. GNOME n'en a pas : la fenêtre s'ouvre depuis le menu."""
        menu = Gtk.Menu()
        for texte, geste in ((t("Open TailscaleConnect", "Ouvrir TailscaleConnect"), lambda: self.fenetre.present()), (t("Copy the link", "Copier le lien"), lambda: self.fenetre.copier_lien()),
                             (t("Disconnect everyone", "Tout couper"), lambda: self.agir([CMD, "couper"])), (None, None),
                             (t("Quit (the remote desktop stays on)", "Quitter (le bureau à distance reste allumé)"), self.quit)):
            e = Gtk.MenuItem(label=texte) if texte else Gtk.SeparatorMenuItem()
            if geste: e.connect("activate", lambda _, g=geste: g())
            menu.append(e)
        menu.show_all()
        bureau = os.environ.get("XDG_CURRENT_DESKTOP", "")
        if "GNOME" in bureau and "X-Cinnamon" not in bureau and "ubuntu" not in bureau: return
        try:
            gi.require_version("XApp", "1.0"); from gi.repository import XApp
            i = XApp.StatusIcon(); i.set_name("tailscaleconnect"); i.set_secondary_menu(menu)
            i.connect("activate", lambda _, b, t: self.fenetre.hide() if self.fenetre.is_active() else self.fenetre.present_with_time(t))
            def poser(nom, texte): i.set_icon_name(nom); i.set_tooltip_text(texte); i.set_visible(True)
        except (ValueError, ImportError):
            try:
                gi.require_version("AyatanaAppIndicator3", "0.1"); from gi.repository import AyatanaAppIndicator3 as A
            except (ValueError, ImportError): return
            i = A.Indicator.new("tailscaleconnect", "tailscaleconnect", A.IndicatorCategory.APPLICATION_STATUS)
            i.set_menu(menu); i.set_status(A.IndicatorStatus.ACTIVE); i.set_secondary_activate_target(menu.get_children()[0])
            def poser(nom, texte): i.set_icon_full(nom, texte); i.set_title(texte)
        self.icone, self.poser = i, poser
        self.poser("tailscaleconnect", "TailscaleConnect")

    def montrer(self):
        attente = [v["nom"] for v in self.vus if v["etat"] == "en_attente"]
        if self.poser:
            qui = ", ".join(v["nom"] for v in self.vus if v["connecte"])
            texte = t("Remote desktop off", "Bureau à distance arrêté") if not self.actif else t(f"{attente[0]} is asking for access", f"{attente[0]} demande l'accès") if attente else \
                t(f"{qui} connected", f"{qui} connecté") if self.sessions else t("Remote desktop ready", "Bureau à distance prêt")
            self.poser("tailscaleconnect-" + ("demande" if attente else "session") if attente or self.sessions else "tailscaleconnect", texte)
        self.fenetre.montrer_etat(); self.fenetre.montrer_lien()

    # -------------------------------------------------------------- commandes
    def battre(self):
        """Toutes les 2 s fenêtre ouverte, demande ou session ; toutes les 6 s sinon."""
        self.tours += 1
        if self.fenetre.is_visible() or self.sessions or any(v["etat"] == "en_attente" for v in self.vus) or self.tours % 3 == 0: self.relire()
        return True

    def relire(self):
        if self.lecture: return
        self.lecture = True

        def fini(code, sortie, _):
            self.lecture = False
            d = lire(sortie); e = d.get("etat") if d.get("actif") is True and isinstance(d.get("etat"), dict) else {}
            avant, self.actif = self.actif, d.get("actif") is True
            self.sessions = e.get("sessions") if isinstance(e.get("sessions"), int) else 0
            self.droits = {str(x.get("nom", "")).lower(): x.get("controle") is True for x in liste(e, "appareils", 32)}
            self.vus = [{"nom": str(v.get("nom", ""))[:63], "ip": str(v.get("ip", ""))[:48], "etat": v.get("etat"), "connecte": v.get("connecte") is True, "regarder": v.get("regarder") is True,
                         "limite": v.get("limite") is True, "reste_s": v["reste_s"] if isinstance(v.get("reste_s"), int) else 0} for v in liste(e, "vus", 32) if NOM.match(str(v.get("nom", "")))]
            for v in self.vus:      # ne redessiner que si quelque chose se voit
                v["reste_s"] = -(-v["reste_s"] // 60) * 60 if v["limite"] else 0
            self.erreur = t("TailscaleConnect is not installed.", "TailscaleConnect n'est pas installé.") if code == 127 else self.erreur
            if self.actif and not avant: self.lire_lien()
            self.montrer()
        lancer([CMD, "garde", "--json"], fini)

    def lire_lien(self):
        def fini(_, sortie, __):
            d = lire(sortie); n, m, u = d.get("taille"), str(d.get("modules", "")), str(d.get("url", ""))
            bon = d.get("pret") is True and isinstance(n, int) and 21 <= n <= 57 and re.fullmatch("[01]{%d}" % (n * n), m) and URL.match(u)
            self.url, self.qr = (u, (n, m)) if bon else ("", (0, ""))
            self.raison = "" if bon else str(d.get("raison") or t("Is Tailscale installed and connected?", "Tailscale est-il installé et connecté ?"))[:160]
            self.fenetre.montrer_lien()
        lancer([CMD, "lien", "--json"], fini)

    def lire_appareils(self):
        def fini(_, sortie, __):
            self.appareils = [{"nom": x["nom"], "ip": str(x.get("ip", ""))[:48], **{c: x.get(c) is True for c in ("en_ligne", "connu", "autorise", "controle", "sans_demander")}}
                              for x in liste(lire(sortie), "appareils", 96) if isinstance(x.get("nom"), str) and NOM.match(x["nom"])]
            self.fenetre.montrer_appareils()
        lancer([CMD, "liste", "--json"], fini)

    def lire_historique(self):
        def fini(_, sortie, __):
            entier = lambda v, defaut: v if isinstance(v, int) and v >= 0 else defaut
            self.faits = [{"quand": x["quand"], "genre": x.get("genre"), "appareil": str(x.get("appareil", ""))[:63], "texte": str(x.get("texte", ""))[:120], "en_cours": x.get("en_cours") is True,
                           "duree_s": entier(x.get("duree_s"), -1), "fois": entier(x.get("fois"), 1)} for x in liste(lire(sortie), "evenements", 40) if re.match(r"\d{4}-\d\d-\d\dT\d\d:\d\d", str(x.get("quand", "")))]
            self.fenetre.montrer_historique()
        lancer([CMD, "historique", "--json", "40"], fini)

    def agir(self, args):
        if self.occupe: return
        self.occupe, self.erreur = True, ""

        def fini(code, _, erreur):
            if code: self.erreur = (erreur.strip() or t("The command failed.", "La commande a échoué."))[:200]

            def apres():      # laisser au service le temps de démarrer ou de s'arrêter
                self.occupe = False; self.relire()
                page = self.fenetre.pages.get_visible_child_name()
                if page == "appareils": self.lire_appareils()
                if page == "historique": self.lire_historique()
            GLib.timeout_add(900, apres)
        lancer(args, fini)

    def demarrage(self, oui):
        try:
            if oui:
                os.makedirs(os.path.dirname(AUTO), exist_ok=True)
                with open(AUTO, "w", encoding="utf-8") as f:
                    f.write("[Desktop Entry]\nType=Application\nName=TailscaleConnect\nIcon=tailscaleconnect\n"
                            f"Exec={os.path.realpath(__file__)} --arriere-plan\n")
            elif os.path.exists(AUTO): os.remove(AUTO)
        except OSError as e: self.erreur = str(e); self.montrer()


if __name__ == "__main__":
    GLib.set_prgname("tailscaleconnect")      # l'icône et le nom de la fenêtre suivent l'entrée de menu
    sys.exit(Appli().run(sys.argv))
