# TailscaleConnect

Bureau à distance pour Omarchy par Tailscale, où rien n'entre sans ton accord.

> 🇬🇧 [Read in English](README.md)

## Démo

![Démo de TailscaleConnect : le widget de la barre sur le PC et le navigateur du téléphone côte à côte](docs/tailscaleconnect/demo.webp)

Le téléphone (Chrome sur un Android virtuel, par le tailnet) ouvre la page du PC ; le PC demande l'accord ; une fois
accepté, le bureau s'affiche sur le téléphone et la barre passe au rouge ; **Tout couper** met fin à la session.
Données de démo uniquement. [MP4 en pleine qualité](https://github.com/PIWI10/TailscaleConnect/releases/download/v0.1.0/tailscaleconnect-demo.mp4).

## Pourquoi

TailscaleConnect est une copie renforcée de [TailRemote](https://github.com/LewisOrton/tailremote) de Lewis Orton
(AGPL-3.0). On garde son moteur, excellent : WebRTC en C pur, HEVC/H.264 matériel, hôte de 500 Ko, n'importe quel
navigateur comme visualiseur. On y ajoute ce qui lui manque dès que le tailnet contient aussi un NAS, des serveurs ou
les machines d'autres personnes.

En mode Tailscale, TailRemote ne demande **aucune authentification** : toute machine du tailnet qui atteint le port
7443 prend la main sur le bureau. Quand tous les appareils sont sur le même compte (PC, téléphone, NAS, VPS), il suffit
qu'une seule machine soit compromise pour que le PC le soit aussi. TailscaleConnect ferme cette porte, et met le tout
dans la barre Omarchy.

| | TailRemote 2.3 | TailscaleConnect |
|---|---|---|
| Qui peut se connecter | tout appareil du tailnet | **liste blanche d'appareils**, vérifiés par `tailscale whois` et **épinglés à leur identifiant stable** au premier contact |
| À chaque nouvelle connexion | rien | **Accepter / Refuser sur le PC** (accord valable 4 h par défaut) |
| Droits | contrôle total | **contrôle** ou **regarder seulement** par appareil (ni clavier, ni souris, ni presse-papiers, ni fichiers) |
| Pendant une session | rien de visible | **bordure rouge** des fenêtres, notifications, pastille rouge dans la barre |
| Arrêt d'urgence | quitter l'appli | **`tailscaleconnect couper`** ou **Super+Ctrl+Alt+Échap** : tout fermé, accords retirés |
| Traçabilité | aucune | **journal** `~/.local/state/tailscaleconnect/journal.jsonl` |
| Réseau local (HTTP en clair) | activable depuis le panneau | **refusé** tant que `reseau_local` n'est pas à `true` |
| Appels vers tailremote.com | mises à jour + traductions | **aucun** (traductions servies par l'hôte, mises à jour coupées) |
| Clavier du téléphone | ignoré par l'hôte Linux (seules les touches spéciales) | **texte tapé tel quel** (accents, €, emoji), quelle que soit la disposition du PC |
| Écran du téléphone en session | se met en veille | **reste allumé** (Screen Wake Lock) jusqu'à la fin de la session |
| Cadence sur un écran à 300 Hz | jusqu'à ~82 images/s pour 60 demandées | **calée sur le départ des captures** (58 à 62 images/s mesurées) |
| Lancement | service activé à la connexion | **à la demande** (service installé, pas activé) |

## Le widget de la barre

TailscaleConnect remplace le widget Tailscale d'Omarchy par un widget en verre : le tailnet, le bureau à distance et
tes machines dans un seul popup.

| Au repos | Session ouverte |
|---|---|
| ![Popup au repos](docs/tailscaleconnect/widget-repos.png) | ![Popup pendant une session](docs/tailscaleconnect/widget-session.png) |

Dans la barre, pendant une session :

<p><img src="docs/tailscaleconnect/pastille-session.png" height="44" alt="Pastille pendant une session"></p>

- **Pastille** : liseré vert quand le tailnet est actif ; liseré rouge, point qui pulse et **Session** pendant une
  session ; point rouge pendant une demande d'accès. Clic gauche : popup. Clic droit : couper / rallumer Tailscale.
  Clic milieu : actualiser.
- **Carte Tailscale** : nom du PC, état et adresse, interrupteur.
- **Carte Bureau à distance** : arrêté, prêt ou en session, interrupteur marche / arrêt du service. Chaque demande
  d'accès dans une carte ambre avec **Refuser** et **Accepter** ; pendant une session, les appareils connectés et un
  gros bouton **Tout couper**.
- **Machines** : en ligne d'abord ; clic = copier l'adresse, boutons envoyer un fichier (Taildrop) et copier.
- **Bouton ⚙** : le panneau Tailscale d'origine d'Omarchy, gardé tel quel (nœud de sortie, Mullvad, comptes).

## Installation

**Depuis une version publiée** (Arch x86_64 ou aarch64, vérifiée avec `SHA256SUMS.txt`) :

```bash
sudo pacman -U tailscaleconnect-*-x86_64.pkg.tar.zst   # depuis https://github.com/PIWI10/TailscaleConnect/releases
tailscaleconnect-widget                                  # widget dans la barre + raccourci de coupure, pour ton utilisateur
omarchy restart shell
```

**Depuis les sources** — prérequis : Omarchy (Hyprland), `cmake`, `ninja`, `wayland-protocols`, PipeWire, Tailscale, `jq`.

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
tailscaleconnect accepter <appareil>      # accepter une demande sans passer par la notification
tailscaleconnect refuser <appareil>       # la refuser (pas de nouvelle demande pendant 2 min)
tailscaleconnect couper                   # tout fermer tout de suite (aussi Super+Ctrl+Alt+Échap)
systemctl --user stop tailscaleconnect    # arrêter
```

Depuis le téléphone (ou une autre machine du tailnet) : ouvrir `https://<pc>.<tailnet>.ts.net:7443`. La page attend la
réponse du PC : une notification « demande d'accès » propose **Accepter** ou **Refuser** (50 s pour répondre), et le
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
- `accord_sur_le_pc` : demander l'accord à chaque nouvelle connexion (sinon la liste blanche suffit).
- `duree_accord_min` : durée d'un accord (1 min à 7 jours).
- `reseau_local` : autoriser le mode réseau local de TailRemote (HTTP en clair + jeton) ; les appareils s'y appellent
  `lan-192-168-1-20`.
- `verifier_maj` : interroger `updates.tailremote.com` (relu chaque minute).

### Journal : `~/.local/state/tailscaleconnect/journal.jsonl`

Une ligne JSON par événement : `demarrage`, `refuse_inconnu`, `empreinte_enregistree`, `empreinte_differente`,
`accord_demande`, `accorde`, `refuse`, `sans_reponse`, `accord_expire`, `session_ouverte`, `session_fermee`, `coupure`,
`arret`.

## Rester proche de TailRemote

Tout l'ajout vit dans des fichiers à part, branchés sur TailRemote en quelques points, pour reprendre ses nouveautés
chaque semaine avec `scripts/tailscaleconnect-amont.sh` (fusion, vérification des points d'accroche, compilation,
tests, banc). Le détail des fichiers et des points d'accroche est dans [le README anglais](README.md#how-it-stays-close-to-tailremote).

## Mesures

ROG Strix G16, écran 2560×1600 à 300 Hz rendu par la RTX 5080 (NVENC), Chromium sans affichage comme visualiseur :

| Cas | Images/s | CPU de l'hôte | CPU de Hyprland |
|---|---|---|---|
| TailRemote, écran immobile | jusqu'à ~82 (60 demandées) | 14 % d'un cœur | ~35 % |
| TailscaleConnect, écran immobile | 58–62 | 12–17 % | ~35 % |
| VA-API Intel au lieu de NVENC | 66 | 63 % | ~38 % |

L'encodeur Intel est écarté sur un PC dont l'écran est rendu par la carte NVIDIA. Le vrai zéro-copie (images allouées
sur la carte NVIDIA et passées à NVENC par EGL/CUDA) gagnerait 20 à 35 % d'un cœur ; pas encore fait.

## Tests

```bash
cmake -S linux -B linux/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build linux/build
ctest --test-dir linux/build                     # 19 tests (17 de TailRemote + bordure + texte)
linux/tests/tailscaleconnect/banc_garde.sh       # 28 vérifications de la garde, sans navigateur ni écran
linux/tests/tailscaleconnect/compare_encodeurs.sh nvenc 15   # banc de performance
```

Vérifié aussi en réel : session depuis un téléphone Android sur le vrai tailnet (accord par la notification, HEVC
2560×1600 à 60 images/s, son), NAS du même tailnet identifié et refusé, coupure en pleine session, lecture seule (le vrai
curseur ne bouge jamais), bordure rouge posée puis remise à l'identique. Le texte du clavier du téléphone a été vérifié
sur le PC (tapé dans un terminal), pas encore depuis un téléphone.

## Limites connues

TailscaleConnect tourne sur Omarchy (Hyprland) et sur les autres compositeurs wlroots comme sway (vérifié sous sway sans
affichage : liste des écrans, flux à 30 images/s, texte du clavier, les 28 vérifications de la garde). Hors Hyprland, pas
de bordure rouge (notifications seulement) ni d'écrans virtuels. GNOME, KDE, Windows et macOS sont prévus dans
[`ROADMAP.md`](ROADMAP.md).

- Si on répond avec `tailscaleconnect accepter`, la notification reste affichée jusqu'à son expiration.
- Si TailscaleConnect est tué (SIGKILL) pendant une session, la bordure reste rouge : `hyprctl reload` la remet.
- L'accord est suivi par adresse IP : un même appareil en IPv4 et en IPv6 fait deux demandes.
- Avec `reseau_local: true`, un visiteur qui a le jeton reçoit la page avec l'état de l'hôte avant l'accord (les API
  restent bloquées jusqu'à l'accord).
- Le widget est une copie figée du widget Tailscale d'Omarchy ; [son README](omarchy/piwi.tailscaleconnect/README.md)
  explique comment reporter les mises à jour d'Omarchy.

## Licence

AGPL-3.0, comme TailRemote (voir [`LICENSE`](LICENSE) et [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md)).
Version modifiée de TailRemote © Lewis Orton ; le README d'origine est dans
[`docs/tailscaleconnect/README.tailremote.md`](docs/tailscaleconnect/README.tailremote.md). Le widget part du widget
Tailscale d'Omarchy (MIT, voir [`omarchy/piwi.tailscaleconnect/README.omarchy.md`](omarchy/piwi.tailscaleconnect/README.omarchy.md)).
