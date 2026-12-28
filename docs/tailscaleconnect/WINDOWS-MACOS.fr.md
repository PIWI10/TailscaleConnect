# Hôtes Windows et macOS

> **macOS : marche sur un vrai Mac** (Apple Silicon, macOS 27, le 2026-12-22). **Windows : marche dans une vraie machine
> virtuelle Windows 11** (le 2026-12-23), pas encore sur un PC physique. Aucun n'est signé. Si tu en essaies un, dis dans une
> issue ce qui marche.
>
> **Avec la v0.3.0** (TailRemote 2.4) : l'hôte Windows a été réessayé dans la machine virtuelle le 2026-12-24 (accord, image, touches,
> texte du téléphone en rafale, presse-papiers, regarder seulement, tout couper). L'hôte macOS a seulement été compilé et testé par
> morceaux sur le vrai Mac : pas encore de session.
>
> **Avec la v0.6.0** : l'hôte Windows a été réessayé dans la machine virtuelle le 2026-12-25 : une requête ou un fichier retenus ne
> survivent pas à une coupure, les lettres ne répondent pas à la fenêtre d'accord, `--duree` et `--regarder`, une session entière. Sur le
> Mac : 52 tests de la garde et du serveur. Limite connue : sur un ordinateur très chargé, le Bloc-notes de Windows 11 peut perdre ou répéter
> des caractères tapés depuis le téléphone (de la v0.3.0 à la v0.5.0 aussi).
>
> **Depuis** (le 2026-12-26, en route vers la v0.7.0) : le menu de l'icône et ses commandes ont été essayés dans la machine virtuelle
> Windows, avec de vrais clics, et testés par le code sur le vrai Mac.

Les hôtes Linux, Windows et macOS prennent leurs décisions dans le même fichier C, `shared/tsconnect/tsc_garde.c`. Liste
blanche, accord sur l'ordinateur, identité Tailscale épinglée, appareils qui regardent seulement, réseau local fermé et
journal fonctionnent de la même façon.

## Ce que la CI vérifie

| | Windows | macOS |
|---|---|---|
| Décisions communes (le même test sur les trois systèmes) | oui | oui, avec ASan/UBSan |
| Vrai serveur HTTP de l'hôte, tailnet inventé | `tests/windows/test_garde.py` | `GardeTests.swift` |
| Tests d'origine de TailRemote, garde en marche | oui | oui |
| Fenêtre d'accord et bandeau rouge | visibles à l'écran et cliqués (`tests/windows/test_fenetres.py`) | ouverts, réponse donnée par le code (`GardeTests.swift`) |
| Vraie session : capture, clavier, presse-papiers | pas par la CI, voir plus bas | pas par la CI, voir plus bas |

## Ce qui a été vérifié sur un vrai Mac

Un Mac mini sans écran, joint depuis Linux par Tailscale :

- image en 1920×1080, 40 à 55 images par seconde, liaison directe ; souris et clavier français ; déverrouillage à distance ;
  écran virtuel sans rien de branché ; bandeau rouge ; coupure propre ;
- un appareil absent de la liste est refusé partout (page, scripts, API), et le port interne de l'appli est injoignable
  depuis le réseau ;
- même pour l'appareil accepté, réglages, réseau local, appareils, mises à jour et commandes de la garde sont refusés, y
  compris avec un en-tête falsifié ;
- le son ; « regarder seulement » pendant une session (touches, clics et texte copié bloqués) ; la fenêtre d'accord à l'écran,
  avec une réponse par `tailscaleconnect accepter`.

Pas vérifié dessus : cliquer à la main dans la fenêtre d'accord.

## Ce qui a été vérifié dans une machine virtuelle Windows 11

Windows 11 Pro en français, sans carte graphique, joint par le réseau local (mode ouvert exprès pour l'essai) :

- l'hôte démarre avec une liste vide, l'accord obligatoire et le réseau local fermé ; un appareil hors liste est refusé même
  avec le bon jeton, et le refus est dans le journal ;
- la demande s'ouvre devant la fenêtre active avec **Non** par défaut, se ferme seule au bout de 50 s et dit ce qui est
  demandé (contrôler, ou voir seulement) ;
- image, souris, clavier français (accents, `@`, `€`, touches mortes), clavier du téléphone avec corrections et emoji,
  presse-papiers ;
- « regarder seulement », activé en pleine session : clics, touches, texte injecté et routes interdites ne font rien, et le
  texte copié n'est pas envoyé ;
- un clic sur le bandeau rouge ferme la session et retire l'accord ;
- `tailscaleconnect accepter` répond à la place de la fenêtre, qui se ferme alors ;
- installeur et désinstalleur : SmartScreen prévient d'abord ; la désinstallation retire le service, les règles de pare-feu
  et les raccourcis, et garde `garde.json` et le journal dans `C:\ProgramData\TailscaleConnect` ;
- avec le déverrouillage à distance : une demande sur un PC verrouillé n'affiche rien sur l'écran de verrouillage et est
  refusée au bout de 50 s ; un appareil déjà accepté voit cet écran et peut y taper ; un redémarrage retire tous les accords.
  Un programme lancé dans ta session ne peut pas cliquer **Oui** à ta place.

Pas vérifié : Tailscale sous Windows, une carte graphique, le son (la machine n'a pas de carte son). L'antivirus de Microsoft
n'a rien reproché au programme.

## Le récupérer

Ouvre la dernière exécution verte dans [Actions](https://github.com/PIWI10/TailscaleConnect/actions) et télécharge le
fichier (il faut un compte GitHub ; ces fichiers expirent) :

- **Build Windows (Unsigned)** : `windows-x64-unsigned-packages`. SmartScreen prévient, car rien n'est signé.
- **Prends une version du 2026-12-25 ou plus récente** : les autres n'ont pas les corrections de la [relecture de sécurité](../../SECURITY.md).
- **CI Checks** : `macos-unsigned-app` (Apple Silicon). Gatekeeper le bloque tant que tu ne l'autorises pas dans
  *Confidentialité et sécurité*.

Depuis la v0.7.0, l'appli a son propre nom, ses dossiers, son service et son identifiant : **TailscaleConnect**. Elle s'installe à côté de
l'original TailRemote, mais les deux ne tournent pas en même temps : ils utilisent le même port Tailscale. Les versions d'essai d'avant
s'appelaient TailRemote : désinstalle-les, et copie `garde.json` depuis l'ancien dossier `TailRemote` pour garder ta liste. Sur un Mac, il
faut autoriser de nouveau l'Enregistrement de l'écran et l'Accessibilité.

## Réglages

| | Fichier |
|---|---|
| Windows | `C:\ProgramData\TailscaleConnect\garde.json` |
| macOS | `~/Library/Application Support/TailscaleConnect/garde.json` |

La liste est vide au départ : personne n'entre. Clic droit sur l'icône près de l'horloge (Windows) ou clic sur celle de la barre des menus
(Mac), puis **Appareils** : autoriser un appareil de ton tailnet, choisir ce qu'il peut faire, **Toujours accepter** ou le retirer. Le même menu
montre l'**Historique** et **Tout couper**. Tout est aussi dans ce fichier, relu aussitôt :

```json
{
  "appareils": { "mon-telephone": { "controle": true }, "ma-tablette": { "controle": false } },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false
}
```

`controle: false` : regarder seulement. `"sans_demander": true` à côté de l'`"id"` Tailscale de l'appareil le laisse entrer sans
demander (« Toujours accepter »). Le journal, `journal.jsonl`, est dans le même dossier.

Une demande ouvre une fenêtre sur l'ordinateur : **Non** est le choix par défaut, et sans réponse en 50 s elle est refusée.
Sur Mac, une case, décochée au départ, permet de toujours accepter l'appareil.
Pendant une session, un bandeau rouge nomme l'appareil ; un clic dessus coupe tout. Dans un terminal :
`tailscaleconnect garde`, `tailscaleconnect accepter <nom>` (`--duree 15` pour 15 minutes, `--regarder` pour regarder seulement), `tailscaleconnect refuser <nom>`, `tailscaleconnect couper`,
`tailscaleconnect liste`, `autoriser`, `retirer`, `toujours`, `demander`, `historique`. Les noms anglais (`guard`, `accept`…) marchent aussi.

Les fenêtres, le menu, le bandeau et les commandes sont en français si Windows ou macOS l'est, en anglais sinon.

## Différences avec Linux

- Un menu au lieu d'un widget, pas de QR code ni de liste de tes autres ordinateurs, et pas de HTTPS intégré pour Headscale : il faut
  Tailscale.
- Mettre à jour une appli Mac non signée peut faire redemander par macOS l'Enregistrement de l'écran et l'Accessibilité.
  Fais-le devant le Mac, pas à distance : sans eux, il n'y a plus d'image pour cliquer.
- Un ordinateur verrouillé ne peut pas afficher la demande : personne de nouveau n'entre. Un appareil accepté depuis moins
  de `duree_accord_min` entre encore.
- Les mises à jour de TailRemote sont coupées : elles installeraient l'original, sans garde. Mets à jour à la main.
- L'hôte ne s'ajoute plus tout seul au démarrage ; ça s'active dans ses réglages. Sous Windows, le **déverrouillage à
  distance** installe un service système qui démarre aussi avec le PC : il reste éteint si tu ne coches pas la case.
- Un appareil qui regarde seulement ne reçoit pas le presse-papiers.
- Windows : installer le pilote d'écran virtuel le télécharge depuis GitHub, ou depuis dl.tailremote.com si GitHub échoue,
  et vérifie son SHA-256. La première installation ne peut se lancer que sur le PC.
