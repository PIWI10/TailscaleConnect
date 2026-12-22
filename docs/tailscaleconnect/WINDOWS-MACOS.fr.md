# Hôtes Windows et macOS

> **État : compilés et testés par la CI, jamais lancés sur un vrai PC ou un vrai Mac, non signés.** Ne compte pas dessus
> pour protéger un ordinateur avant de les avoir vérifiés toi-même. Si tu en essaies un, dis dans une issue ce qui marche.

Les hôtes Linux, Windows et macOS prennent leurs décisions dans le même fichier C, `shared/tsconnect/tsc_garde.c`. Liste
blanche, accord sur l'ordinateur, identité Tailscale épinglée, appareils qui regardent seulement, réseau local fermé et
journal fonctionnent de la même façon.

## Ce que la CI vérifie

| | Windows | macOS |
|---|---|---|
| Décisions communes (364 vérifications) | oui | oui, avec ASan/UBSan |
| Vrai serveur HTTP de l'hôte, tailnet inventé | `tests/windows/test_garde.py` | `GardeTests.swift` |
| Tests d'origine de TailRemote, garde en marche | oui | oui |
| Fenêtre d'accord et bandeau rouge | visibles à l'écran et cliqués (`tests/windows/test_fenetres.py`) | ouverts, réponse donnée par le code (`GardeTests.swift`) |
| Vraie session : Tailscale, capture, clavier, son | **non** | **non** |

## Le récupérer

Ouvre la dernière exécution verte dans [Actions](https://github.com/PIWI10/TailscaleConnect/actions) et télécharge le
fichier (il faut un compte GitHub ; ces fichiers expirent) :

- **Build Windows (Unsigned)** : `windows-x64-unsigned-packages`. SmartScreen prévient, car rien n'est signé.
- **CI Checks** : `macos-unsigned-app` (Apple Silicon). Gatekeeper le bloque tant que tu ne l'autorises pas dans
  *Confidentialité et sécurité*.

L'appli s'appelle toujours TailRemote sur les deux systèmes. Ne l'installe pas à côté de l'originale : elles partagent
leurs réglages.

## Réglages

| | Fichier |
|---|---|
| Windows | `C:\ProgramData\TailRemote\garde.json` |
| macOS | `~/Library/Application Support/TailRemote/garde.json` |

La liste est vide au départ : personne n'entre. Ajoute ton téléphone par son nom Tailscale ; c'est pris en compte aussitôt :

```json
{
  "appareils": { "mon-telephone": { "controle": true }, "ma-tablette": { "controle": false } },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false
}
```

`controle: false` : regarder seulement. Le journal, `journal.jsonl`, est dans le même dossier.

Une demande ouvre une fenêtre sur l'ordinateur : **Non** est le choix par défaut, et sans réponse en 50 s elle est refusée.
Pendant une session, un bandeau rouge nomme l'appareil ; un clic dessus coupe tout. Dans un terminal :
`tailremote garde`, `tailremote accepter <nom>`, `tailremote refuser <nom>`, `tailremote couper`.

## Différences avec Linux

- Pas de widget, de QR code ni de liste de tes autres ordinateurs, et pas de HTTPS intégré pour Headscale : il faut
  Tailscale.
- Un ordinateur verrouillé ne peut pas afficher la demande : personne de nouveau n'entre. Un appareil accepté depuis moins
  de `duree_accord_min` entre encore.
- Les mises à jour de TailRemote sont coupées : elles installeraient l'original, sans garde. Mets à jour à la main.
- L'hôte ne s'ajoute plus tout seul au démarrage ; ça s'active dans ses réglages.
- Un appareil qui regarde seulement ne reçoit pas le presse-papiers.
- Windows : installer le pilote d'écran virtuel le télécharge depuis GitHub, ou depuis dl.tailremote.com si GitHub échoue,
  et vérifie son SHA-256. La première installation ne peut se lancer que sur le PC.
