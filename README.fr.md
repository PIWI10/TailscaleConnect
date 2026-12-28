# TailscaleConnect

Bureau à distance pour Omarchy par Tailscale, où rien n'entre sans ton accord.

> 🇬🇧 [Read in English](README.md)

## Démo

<p align="center"><img src="docs/vitrine/banniere.png" width="100%" alt="TailscaleConnect : ton PC dans le navigateur de ton téléphone, avec ton accord"></p>

**Ton PC Windows, Mac ou Linux dans le navigateur de ton téléphone, par Tailscale. Personne n'entre sans ton accord.**

<p align="center"><a href="https://github.com/PIWI10/TailscaleConnect/releases/download/v0.7.0/tailscaleconnect-0.7.0.mp4"><img src="docs/tailscaleconnect/demo.webp" width="100%" alt="Le film : dessiner sur un PC depuis un téléphone, accepter une demande, choisir les droits, tout couper"></a></p>

Vraie session : un navigateur de la taille d'un téléphone pilote un PC Windows 11. Les temps d'attente sont coupés, les noms d'appareils
sont des exemples. [Voir avec le son (40 s)](https://github.com/PIWI10/TailscaleConnect/releases/download/v0.7.0/tailscaleconnect-0.7.0.mp4).
Windows et Mac : [installer et limites connues](docs/tailscaleconnect/WINDOWS-MACOS.fr.md).

## Pourquoi

TailscaleConnect est une copie renforcée de [TailRemote](https://github.com/LewisOrton/tailremote) de Lewis Orton
(AGPL-3.0). On garde son moteur, excellent : WebRTC en C pur, HEVC/H.264 matériel, hôte de 500 Ko, n'importe quel
navigateur comme visualiseur. On y ajoute ce qui lui manque dès que le tailnet contient aussi un NAS, des serveurs ou
les machines d'autres personnes.

En mode Tailscale, TailRemote ne demande **aucune authentification** : toute machine du tailnet qui atteint le port
7443 prend la main sur le bureau. Quand tous les appareils sont sur le même compte (PC, téléphone, NAS, VPS), il suffit
qu'une seule machine soit compromise pour que le PC le soit aussi. TailscaleConnect ferme cette porte, et met le tout
dans la barre Omarchy.

| | TailRemote 2.4 | TailscaleConnect |
|---|---|---|
| Qui peut se connecter | tout appareil du tailnet | **liste blanche d'appareils**, vérifiés par `tailscale whois` et **épinglés à leur identifiant stable** au premier contact |
| À chaque nouvelle connexion | rien | **Accepter / Refuser sur le PC** (accord valable 4 h par défaut), ou un accès de **15 min, 1 h**, ou **regarder seulement cette fois** ; un appareil de confiance peut être **toujours accepté** |
| Droits | contrôle total | **contrôle** ou **regarder seulement** par appareil (ni clavier, ni souris, ni presse-papiers, ni fichiers) |
| Pendant une session | rien de visible | **bordure rouge** des fenêtres, notifications, pastille rouge dans la barre |
| Arrêt d'urgence | quitter l'appli | **`tailscaleconnect couper`** ou **Super+Ctrl+Alt+Échap** : tout fermé, accords retirés |
| Traçabilité | aucune | **journal** `~/.local/state/tailscaleconnect/journal.jsonl` |
| Réseau local (HTTP en clair) | s'active tout seul sans Tailscale, et s'annonce sur le réseau | **refusé** tant que `reseau_local` n'est pas à `true`, jamais annoncé |
| Appels vers tailremote.com | mises à jour + traductions ; installe ses propres mises à jour | **aucun** (traductions servies par l'hôte, mises à jour coupées : elles retireraient la garde) |
| Clavier du téléphone | envoyé mot par mot | **tapé en direct, lettre par lettre** (accents, €, emoji, correction automatique), avec la disposition du PC ; Ctrl+A reste Ctrl+A en AZERTY |
| Écran du téléphone en session | se met en veille | **reste allumé** (Screen Wake Lock) jusqu'à la fin de la session |
| Cadence sur un écran à 300 Hz | jusqu'à ~82 images/s pour 60 demandées | **calée sur le départ des captures** (58 à 62 images/s mesurées) |
| Lancement | service activé à la connexion | **à la demande** par défaut ; interrupteur **Lancer au démarrage** dans le widget (éteint tant que tu ne l'allumes pas) |
| Sans Tailscale Inc. | il faut `tailscale serve` et un certificat `ts.net` | marche aussi avec un **[Headscale](docs/tailscaleconnect/HEADSCALE.fr.md)** hébergé chez toi et ton propre certificat |
| Bureaux | Hyprland, sway, GNOME, KDE | les mêmes, plus **Linux Mint et les autres bureaux X11** |
| Capture sur une carte NVIDIA | par la mémoire du processeur | **reste sur la carte** (3 à 4 % d'un cœur au lieu de 10 à 53 %) |
| Partager le lien | adresse `tailscale serve` dans le panneau natif | **lien + QR code dans le widget de la barre**, `tailscaleconnect lien --qr` dans un terminal |

## Comparaison

Le tableau comparatif de TailRemote, avec une colonne TailscaleConnect en plus. **La colonne TailscaleConnect est la
nôtre et ne dit que ce qui a été vérifié sur cette copie ; toutes les autres colonnes sont reprises du
[README de TailRemote](https://github.com/LewisOrton/tailremote#how-it-compares) (Lewis Orton), sans nouvelle
vérification ici.**

| | **TailscaleConnect** | TailRemote | TeamViewer / AnyDesk | RustDesk | Parsec | Moonlight + Sunshine |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **Visualiseur dans le navigateur** | **Oui (tout navigateur)** | **Yes (any browser)** | Web (account / cloud) | Web (Pro / preview) | No | No |
| **Taille du paquet hôte** | **539 Ko** `.pkg.tar.zst` Arch x86_64, **402 Ko** `.deb` amd64 (v0.6.0) | **0.54 MB** macOS / **0.52 MB** Win / **272 KB** Omarchy | ~100-200 MB+ | ~20-40 MB | ~25-70 MB | ~40-100+ MB |
| **Sans cloud d'éditeur ni abonnement** | **Oui** (AGPL-3.0, tailnet seulement, aucun appel à tailremote.com) | **Yes** (AGPL-3.0, Tailscale / LAN) | No (paid / popups) | Self-host or relay | Account / Warp paid | **Yes** (LAN / VPN) |
| **HEVC matériel jusqu'à 120 i/s** | **Oui** (moteur de TailRemote ; 60 i/s en 2560×1600 mesurées ici, 120 non testé) | **Yes** | No (office FPS) | Partial | **Yes** | **Yes** |
| **Écran virtuel + Match screen** | écrans sans affichage de Hyprland (ceux de TailRemote, Hyprland seulement) | **Yes** (native / 1-click VDD) | Limited / paid | Manual setup | Paid (Warp) | Manual setup |
| **Déverrouillage à distance (Lock / UAC)** | Pas sous Linux ; l'assistant de TailRemote marche sous macOS (vérifié), pas essayé sous Windows | **Yes** (native helper) | **Yes** | **Yes** | Limited | **Yes** |
| **CLI pour agents + `SKILL.md`** | **Oui** (celle de TailRemote, plus `garde` / `accepter` / `refuser` / `couper` / `lien` / `appareils` / `regarder` / `liste` / `autoriser` / `retirer` / `historique`) | **Yes** | No | No | No | No |
| **Dépannage ponctuel d'un proche** | Non (le visiteur doit être sur ton tailnet et sur la liste) | No (needs Tailscale or LAN/VPN) | **Yes** | **Yes** | Account | No (LAN / VPN) |
| **Hôte Linux** | **Oui** (Omarchy, Linux Mint, GNOME, KDE, sway) | **Yes** (Omarchy · Arch / Hyprland) | **Yes** | **Yes** | Client only | **Yes** |
| **HDR / 4:4:4 / manette** | Non | No (4:2:0 SDR desktop focus) | No | No | **Yes** (4:4:4 paid) | **Yes** |

Qui peut se connecter et ce que le PC montre pendant une session : voir le tableau de la section [Pourquoi](#pourquoi).

## Le widget de la barre

TailscaleConnect remplace le widget Tailscale d'Omarchy par un widget en verre : le tailnet, le bureau à distance et
tes machines dans un seul popup.

| Prêt, lien et QR code | Session ouverte |
|---|---|
| ![Popup prêt, avec le lien et son QR code](docs/tailscaleconnect/widget-partage.png) | ![Popup pendant une session](docs/tailscaleconnect/widget-session.png) |

Dans la barre, pendant une session :

<p><img src="docs/tailscaleconnect/pastille-session.png" height="44" alt="Pastille pendant une session"></p>

- **Pastille** : liseré vert quand le tailnet est actif ; liseré rouge, point qui pulse et **Session** pendant une
  session ; point rouge pendant une demande d'accès. Clic gauche : popup. Clic droit : couper / rallumer Tailscale.
  Clic milieu : actualiser.
- **Carte Tailscale** : nom du PC, état et adresse, interrupteur.
- **Carte Bureau à distance** : arrêté, prêt ou en session, interrupteur marche / arrêt du service. Chaque demande
  d'accès dans une carte ambre avec **Refuser**, **Regarder** et **Accepter**, pour 15 min, 1 h, cette fois ou toujours ; pendant une session, les appareils connectés et un
  gros bouton **Tout couper**.
- **Ligne Partager** (tailnet actif, hors session) : le lien de connexion `https://<pc>.<tailnet>.ts.net:7443`, un
  bouton **Copier** et un bouton **QR code**. On scanne le QR code avec le téléphone au lieu de taper l'adresse.
- Interrupteur **Lancer au démarrage**, éteint par défaut : active ou désactive le service utilisateur. L'accord sur le
  PC reste demandé dans tous les cas.
- **Machines** : en ligne d'abord ; clic = copier l'adresse, boutons envoyer un fichier (Taildrop) et copier. Un
  ordinateur du tailnet où TailscaleConnect tourne a un bouton **Connecter ↗** qui l'ouvre dans le navigateur, comme
  « My Devices » dans le panneau de TailRemote (voir plus bas).
- **Bouton ⚙** : le panneau Tailscale d'origine d'Omarchy, gardé tel quel (nœud de sortie, Mullvad, comptes).

### Qui peut se connecter, et qui l'a fait

<p><img src="docs/tailscaleconnect/widget-acces.png" width="100%" alt="Une demande d'accès avec ses durées, la liste des appareils autorisés et l'historique (données de démo)"></p>

- **Toujours accepter** : pour un appareil à toi, choisis « Toujours » sur la demande, ou « Toujours accepter » dans **Appareils**, et ce PC
  ne demande plus rien pour lui. Éteint au départ, un appareil à la fois, lié à son identité Tailscale, jamais par le réseau local. Celui qui
  a cet appareil en main, déverrouillé, entre.
- **Demande d'accès** : avec 15 min ou 1 h, la session elle-même s'arrête à la fin. **Regarder** laisse voir l'écran pour cette
  fois, sans rien toucher. La notification propose les mêmes choix, et se ferme dès que tu réponds, où que ce soit.
- **Appareils** : tous ceux de ton tailnet. On en autorise un (contrôler ou regarder), on change ses droits ou on le retire ; sa
  session s'arrête aussitôt. Un nouvel appareil est lié tout de suite à son identifiant Tailscale : un autre ne peut pas prendre
  son nom.
- **Historique** : les dernières sessions avec leur durée, les refus et les coupures.

La même chose dans un terminal, sur tous les bureaux :

```bash
tailscaleconnect liste                                  # les appareils de ton tailnet, autorisés ou non
tailscaleconnect autoriser mon-telephone [--regarder]   # l'autoriser (--regarder : sans rien toucher)
tailscaleconnect retirer mon-telephone                  # le retirer et fermer sa session
tailscaleconnect accepter mon-telephone --duree 15      # accepter la demande en cours, pour 15 minutes
tailscaleconnect toujours mon-telephone                 # toujours l'accepter, sans demander (demander mon-telephone : redemander)
tailscaleconnect historique
```

Sur les bureaux autres qu'Omarchy, [une petite fenêtre](#installation) fait la même chose. Les hôtes Windows et macOS ont leur propre
panneau, avec le lien et son QR code.

### Partager le lien

Le lien est le même pour tous les appareils : **tout appareil de ton tailnet inscrit sur la liste** peut l'ouvrir dans
un navigateur (téléphone, tablette, autre PC, n'importe quel système), et le PC demande l'accord comme d'habitude. Le
widget le calcule à partir de `tailscale status`, même bureau à distance arrêté (la légende dit alors de l'activer). Il
ne marche **pas** pour quelqu'un hors de ton tailnet : Tailscale n'achemine cette adresse que vers tes appareils.
Dans un terminal :

```bash
tailscaleconnect lien          # le lien
tailscaleconnect lien --qr     # le lien et un QR code dessiné dans le terminal
omarchy-shell omarchy.tailscale share   # ouvrir le popup sur le QR code (à mettre sur une touche si tu veux)
```

### Tes autres ordinateurs

<p><img src="docs/tailscaleconnect/widget-appareils.png" width="320" alt="Liste des machines avec les boutons Regarder et Connecter sur un ordinateur où TailscaleConnect tourne (données de démo)"></p>

Installe TailscaleConnect sur chacun de tes ordinateurs et chaque widget devient un petit poste de pilotage : ceux où il
tourne ont deux boutons, **Regarder** et **Connecter**. Pour les trouver, le widget essaie seulement une connexion TCP sur le port 7443 de chaque
ordinateur en ligne (Linux, Windows, macOS ; pas les téléphones). Rien n'atteint le serveur web de l'autre PC : l'essai
ne déclenche ni demande d'accès ni ligne de journal là-bas, contrairement à la sonde de TailRemote (`GET /api/device`).
C'est toujours l'autre PC qui décide : ce PC doit être sur sa liste, et il demande l'accord comme d'habitude.

```bash
tailscaleconnect appareils          # tes autres ordinateurs, et ceux où TailscaleConnect tourne
tailscaleconnect regarder <nom>     # voir l'écran de l'un d'eux en direct
```

**Regarder** montre l'autre écran en direct dans une fenêtre à part et ne touche à rien : ni souris, ni clavier, ni
presse-papiers, ni fichier, ni taille d'écran ne sont envoyés. Celui qui se sert de cet ordinateur n'est pas dérangé, alors
que **Connecter** prend la main et ferme sa session. Ça marche aussi avec un hôte plus ancien, et il faut Chromium, Chrome,
Brave, Edge ou Vivaldi sur ce PC. C'est une sécurité pour toi, pas un droit donné par l'autre PC : pour interdire à un
appareil de le contrôler, mets `controle: false` là-bas.

Sur un téléphone ou une tablette, ouvre le lien une fois puis **Ajouter à l'écran d'accueil** dans le navigateur : la
page s'installe comme une appli (TailscaleConnect, « TSConnect » sous l'icône) qui ouvre directement ce PC. Pas encore
essayé sur un vrai téléphone.

## Installation

**Omarchy / Arch, depuis une version publiée** (x86_64 ou aarch64, vérifiée avec `SHA256SUMS.txt`) :

```bash
sudo pacman -U tailscaleconnect-*-x86_64.pkg.tar.zst   # depuis https://github.com/PIWI10/TailscaleConnect/releases
tailscaleconnect-widget                                  # widget dans la barre + raccourci de coupure, pour ton utilisateur
omarchy restart shell
```

**Linux Mint 22, Ubuntu 24.04, Debian 13** (et suivants ; amd64 ou arm64). Installer d'abord [Tailscale](https://tailscale.com/download/linux), puis :

```bash
sudo apt install ./tailscaleconnect_*_amd64.deb          # depuis https://github.com/PIWI10/TailscaleConnect/releases
sudo tailscale up && sudo tailscale set --operator=$USER   # ton utilisateur peut publier le lien sans root
```

Ouvre **TailscaleConnect** depuis le menu : allume le bureau à distance, autorise ton téléphone dans **Appareils**, et scanne le QR
code. Personne n'est autorisé tant que tu ne l'as pas fait.

<p><img src="docs/tailscaleconnect/appli.png" width="100%" alt="La petite fenêtre : une demande d'accès avec le lien et son QR code, les appareils, une session en cours avec l'historique (données de démo)"></p>

La fenêtre montre le lien et son QR code, les demandes d'accès et leurs durées, les appareils, l'historique et **Tout couper**. Sur
Linux Mint, elle laisse une icône près de l'horloge, ambre quand quelqu'un demande l'accès, rouge pendant une session ; KDE la montre
aussi. GNOME n'a pas ces icônes : on ouvre la fenêtre depuis le menu. La fenêtre a été vérifiée sur Linux Mint, KDE et GNOME, dans des
conteneurs.

**GNOME et KDE** redemandent, avec leur propre fenêtre de partage, à la toute première connexion. Sous GNOME, activer
**Autoriser l'interaction à distance** avant **Partager**, sinon le visiteur ne peut que regarder. Le bureau retient la réponse.

**Omarchy, depuis les sources** — prérequis : Omarchy (Hyprland), `cmake`, `ninja`, `wayland-protocols`, PipeWire, `libei`, `libxtst`, `libxdamage`, `libxrandr`, Tailscale, `jq`.

```bash
git clone https://github.com/PIWI10/TailscaleConnect
cd TailscaleConnect
linux/packaging/tailscaleconnect/installer.sh
omarchy restart shell
```

Le script compile, lance les tests, installe dans `~/.local/opt/tailscaleconnect` (binaire + page web), crée la
commande `~/.local/bin/tailscaleconnect` et l'unité `tailscaleconnect.service` **sans l'activer**. Il copie le widget
dans `~/.config/omarchy/plugins/piwi.tailscaleconnect` et le met à la place du widget Tailscale dans la barre (après
une sauvegarde de `shell.json`), et ajoute le raccourci de coupure **Super+Ctrl+Alt+Échap** dans
`~/.config/hypr/bindings.lua` s'il n'y est pas déjà (après une sauvegarde). Rien en root.

Une fois, côté Tailscale : activer **HTTPS Certificates** dans la
[console d'administration](https://login.tailscale.com/admin/dns), pour que `tailscale serve` puisse publier
`https://<pc>.<tailnet>.ts.net:7443`. Les noms des machines qui demandent un certificat apparaissent alors dans les
registres publics de transparence des certificats.

## Utilisation

```bash
tailscaleconnect up                       # lancer (ou systemctl --user start tailscaleconnect, ou l'interrupteur du widget)
tailscaleconnect garde                    # appareils autorisés, demandes en cours, sessions
tailscaleconnect accepter <appareil>      # accepter une demande sans passer par la notification [--duree minutes] [--regarder] [--toujours]
tailscaleconnect refuser <appareil>       # la refuser (pas de nouvelle demande pendant 2 min)
tailscaleconnect couper                   # tout fermer tout de suite (aussi Super+Ctrl+Alt+Échap)
tailscaleconnect liste                    # appareils de ton tailnet, autorisés ou non (autoriser / retirer <appareil> pour changer)
tailscaleconnect historique [n]           # dernières sessions et derniers refus
tailscaleconnect lien [--qr]              # lien de connexion pour tes appareils (et son QR code)
tailscaleconnect appareils                # tes autres ordinateurs, et ceux où TailscaleConnect tourne
tailscaleconnect regarder <nom>           # voir un autre ordinateur en direct, sans rien toucher
systemctl --user stop tailscaleconnect    # arrêter
systemctl --user enable tailscaleconnect  # lancer à l'ouverture de session (comme l'interrupteur ; disable pour annuler)
```

L'appli est en français si ton système l'est, en anglais sinon ; `TSCONNECT_LANGUE=fr` ou `en` pour choisir. Les commandes ont aussi un
nom anglais (`guard`, `accept`, `disconnect`…), et les deux marchent toujours. Dans la sortie `--json`, les clés, `genre` et les états
(`etat`) sont les mêmes dans les deux langues ; les textes à lire suivent la langue : `texte`, `raison`, et `appareil` dans `historique`
quand il s'agit de ce PC ou d'un appareil inconnu.

Depuis le téléphone (ou une autre machine du tailnet) : ouvrir `https://<pc>.<tailnet>.ts.net:7443`. La page attend la
réponse du PC : une notification « demande d'accès » propose **Accepter**, **Refuser**, **15 min** ou **Regarder** (50 s pour répondre ; GNOME montre les trois premiers), et le
widget montre la même demande.

### Réglages : `~/.config/tailscaleconnect/garde.json`

Créé au premier lancement **sans aucun appareil autorisé**, relu à chaud.

```json
{
  "appareils": {
    "mon-telephone": { "controle": true },
    "tablette-salon": { "controle": false }
  },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false,
  "verifier_maj": false
}
```

- `appareils` : nom Tailscale de l'appareil (première partie du nom MagicDNS, comme dans `tailscale status`).
  `controle: false` = regarder seulement. `"id": "n…CNTRL"` (facultatif) impose son StableID Tailscale ; sans lui, le
  StableID vu au premier contact est noté dans `~/.local/state/tailscaleconnect/empreintes.json`, et une autre machine
  qui prendrait ensuite ce nom est refusée (un appareil peut changer son nom, pas son identifiant).
- `"sans_demander": true` sur un appareil : toujours accepté, rien n'est demandé sur le PC (écrit par `toujours` / `demander`). Ignoré sans
  `"id"`, et pour un appareil du réseau local. Le refuser ou tout couper le bloque quand même deux minutes.
- `accord_sur_le_pc` : demander l'accord à chaque nouvelle connexion (sinon la liste blanche suffit).
- `duree_accord_min` : combien de temps un accord permet de se connecter (1 min à 7 jours). Une session déjà ouverte continue
  après ; seule une durée choisie en acceptant l'arrête.
- `reseau_local` : autoriser le mode réseau local de TailRemote (HTTP en clair + jeton) ; les appareils s'y appellent
  `lan-192-168-1-20`.
- `certificat` : `{"fichier": "…", "cle": "…"}`, seulement pour un tailnet sans certificats `ts.net` : l'hôte fait le HTTPS
  lui-même au lieu de `tailscale serve`. Voir [Headscale et ton propre certificat](docs/tailscaleconnect/HEADSCALE.fr.md).
- `verifier_maj` : interroger `updates.tailremote.com` (relu chaque minute).

### Journal : `~/.local/state/tailscaleconnect/journal.jsonl`

Une ligne JSON par événement : `demarrage`, `refuse_inconnu`, `empreinte_enregistree`, `empreinte_differente`,
`accord_demande`, `accorde`, `refuse`, `sans_reponse`, `accord_expire`, `session_ouverte`, `session_fermee`, `coupure`,
`session_arretee` (retiré, refusé ou durée écoulée), `appareil_autorise`, `appareil_retire`, `arret`.

## Rester proche de TailRemote

Tout l'ajout vit dans des fichiers à part, branchés sur TailRemote en quelques points, pour reprendre ses nouveautés
chaque semaine avec `scripts/tailscaleconnect-amont.sh` (fusion, vérification des points d'accroche, compilation,
tests, banc). Le détail des fichiers et des points d'accroche est dans [le README anglais](README.md#how-it-stays-close-to-tailremote).

## Sous le capot

Ce qui se passe quand un appareil ouvre le lien (ici l'hôte Linux ; les hôtes Windows et macOS appellent la même garde) :

```mermaid
flowchart LR
  B["Navigateur<br>téléphone, tablette, PC"] -->|"WireGuard (Tailscale)"| S["tailscale serve<br>https :7443"]
  S -->|"127.0.0.1:7442<br>relais appartenant à root"| H["TailHTTP<br>(TailRemote)"]
  H --> G{"garde TailscaleConnect"}
  G -->|"tailscale whois<br>nom + StableID"| L["liste blanche<br>garde.json"]
  G -->|"nouvel appareil"| A["Accepter / Refuser<br>notification + widget"]
  G -->|"autorisé"| W["session WebRTC<br>TailRTC · HEVC · son · saisie"]
  W -.->|"bordure rouge, journal,<br>Super+Ctrl+Alt+Échap"| P["toi, sur le PC"]
```

Les schémas de TailRemote (architecture et pile native), de Lewis Orton, sont repris dans
[le README anglais](README.md#under-the-hood), avec ses graphiques de performance.

## Mesures

ROG Strix G16, écran 2560×1600 à 300 Hz rendu par la RTX 5080 (NVENC), Chromium sans affichage comme visualiseur :

| Cas | Images/s | CPU de l'hôte | CPU de Hyprland |
|---|---|---|---|
| TailRemote, écran immobile | jusqu'à ~82 (60 demandées) | 14 % d'un cœur | ~35 % |
| TailscaleConnect avant le 22/12/2026, écran immobile | 58–62 | 12–17 % | ~35 % |
| VA-API Intel au lieu de NVENC | 66 | 63 % | ~38 % |

L'encodeur Intel est écarté sur un PC dont l'écran est rendu par la carte NVIDIA.

Depuis le 22/12/2026, l'image reste sur la carte NVIDIA, du compositeur à l'encodeur. Même binaire, même écran, 6 s par
ligne, `TSCONNECT_ZERO_COPIE=0` pour l'ancien chemin :

| Flux | Chemin | Images/s | CPU de l'hôte | CPU de Hyprland |
|---|---|---|---|---|
| 2560×1600 | mémoire du processeur | 61 | 10 % | 27 % |
| 2560×1600 | **sur la carte** | 61 | **4 %** | **17 %** |
| 1600×1000 (réduit) | mémoire du processeur | 61 | 53 % | 26 % |
| 1600×1000 (réduit) | **sur la carte** | 61 | **3 %** | **16 %** |

La réduction fait maintenant la moyenne de tous les pixels couverts au lieu de quatre voisins : le texte reste lisible en
petit. Comparée à une vraie capture d'écran, l'image reçue passe de 31 à 41 dB en 1600×1000 et de 25 à 37 dB en 896×560
(`verifier_image.sh`). Si la carte ou le compositeur refuse ces tampons, la capture revient seule à la mémoire du
processeur. Vérifié seulement sur une RTX 5080 avec Hyprland.

Les graphiques de performance de TailRemote (9 applis de bureau à distance à 240 ms, TailRTC face à libwebrtc, TailHTTP)
sont dans [le README anglais](README.md#tailremotes-engine-benchmarks) : mesurés et publiés par Lewis Orton pour
TailRemote, surtout sur des hôtes macOS et Windows, et pas refaits sur cette copie.

## Tests

```bash
cmake -S linux -B linux/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build linux/build
ctest --test-dir linux/build                     # 27 tests (ceux de TailRemote + garde commune + bordure + texte + disposition + lien + appareils + regarder + relais HTTPS)
node --test tests/*.test.mjs                     # la page, clavier tactile compris
linux/tests/tailscaleconnect/banc_garde.sh       # 51 vérifications de la garde, sans navigateur ni écran
linux/tests/tailscaleconnect/banc_sessions.sh    # de vraies sessions : elles s'arrêtent quand il faut, réponses de la notification
linux/tests/tailscaleconnect/banc_chromium.sh    # texte et emoji du téléphone dans Chromium, dans un sway invisible
linux/tests/tailscaleconnect/compare_encodeurs.sh nvenc 15   # banc de performance
linux/tests/tailscaleconnect/verifier_image.sh   # l'image reçue est-elle bien l'écran ? (comparée en mémoire)
linux/tests/tailscaleconnect/headscale/banc_headscale.sh   # 22 vérifications sur un tailnet Headscale jetable (Docker ; 20 sans GPU=)
linux/tests/tailscaleconnect/mint/banc_mint.sh   # Linux Mint 22 avec son bureau Cinnamon, dans un conteneur sans réseau (Docker)
linux/tests/tailscaleconnect/wayland/banc_wayland.sh gnome   # pareil pour GNOME, ou kde (Docker)
```

Vérifié aussi en réel : session depuis un téléphone Android sur le vrai tailnet (accord par la notification, HEVC
2560×1600 à 60 images/s, son), NAS du même tailnet identifié et refusé, coupure en pleine session, lecture seule (le vrai
curseur ne bouge jamais), bordure rouge posée puis remise à l'identique. Le clavier du téléphone a été
vérifié avec le vrai Gboard (Android virtuel) et des saisies simulées, dans une session Hyprland isolée avec fcitx5 :
foot, kitty (X11), Zen (Firefox), Chromium en Wayland et en X11.

## Limites connues

| Bureau | Ce qui a été vérifié |
|---|---|
| **Omarchy** (Hyprland) | tout, tous les jours, sur un vrai PC |
| **Linux Mint 22** (Cinnamon, X11) | dans un conteneur : image, souris, touches AZERTY, clavier du téléphone avec emoji, presse-papiers dans les deux sens, regarder seulement, cadre rouge, Accepter depuis la notification ; installation du `.deb`, lancement par le menu et à l'ouverture de session. Pas encore sur un vrai PC : son, plusieurs écrans, encodage matériel |
| **GNOME 51, KDE Plasma 6.8** (Wayland) | dans un conteneur, applis du bureau et Chromium : image, souris, touches, clavier du téléphone avec emoji, presse-papiers, regarder seulement ; la fenêtre de partage de GNOME (celle de KDE n'a pas été vue, sa réponse était posée d'avance). Pas de cadre rouge : le bureau montre son propre témoin de partage. Pas encore sur un vrai PC |
| **sway** | sans affichage : liste des écrans, flux à 30 images/s, texte du clavier, les 46 vérifications de la garde. Pas de bordure rouge (notifications seulement) |

Xfce et MATE passent par le même code X11 et n'ont pas été essayés. Les versions plus anciennes de GNOME et KDE (Ubuntu 24.04, Debian 13) non plus.
Sous KDE, le `.deb` est compilé avec un `libei` trop ancien pour envoyer du texte libre : les caractères absents du clavier (emoji, `Ç`)
y sont perdus ; le paquet Arch les tape.

**Les hôtes Windows et macOS existent avec la même garde.** L'hôte macOS a été vérifié sur un vrai Mac, l'hôte Windows dans
une machine virtuelle Windows 11. Aucun n'est signé : ce sont des fichiers de CI, pas des versions publiées. À lire
d'abord : [Hôtes Windows et macOS](docs/tailscaleconnect/WINDOWS-MACOS.fr.md).

- Quand le bureau masque les notifications (vidéo ou jeu en plein écran, ne pas déranger), la demande d'accès ne
  s'affiche pas : elle reste ouverte 50 s dans le widget et pour `tailscaleconnect accepter`.
- Les emoji tapés au téléphone dans les applis Chromium sous Wayland sont justes sous Hyprland ; sous sway ils sortent mal
  (Chromium coupe le caractère, et la fenêtre active n'y est pas connue).
- Le lien ne marche que dans ton tailnet ; on ne peut pas inviter quelqu'un qui n'en fait pas partie.
- Si TailscaleConnect est tué (SIGKILL) pendant une session, la bordure reste rouge : `hyprctl reload` la remet.
- Sous Linux avec `reseau_local: true`, un visiteur qui a le jeton reçoit la page avec l'état de l'hôte avant l'accord (les API
  restent bloquées jusqu'à l'accord).
- Le widget est une copie figée du widget Tailscale d'Omarchy ; [son README](omarchy/piwi.tailscaleconnect/README.md)
  explique comment reporter les mises à jour d'Omarchy.

## Licence

AGPL-3.0, comme TailRemote (voir [`LICENSE`](LICENSE) et [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md)).
Version modifiée de TailRemote © Lewis Orton ; le README d'origine est dans
[`docs/tailscaleconnect/README.tailremote.md`](docs/tailscaleconnect/README.tailremote.md). Le widget part du widget
Tailscale d'Omarchy (MIT, voir [`omarchy/piwi.tailscaleconnect/README.omarchy.md`](omarchy/piwi.tailscaleconnect/README.omarchy.md)).
