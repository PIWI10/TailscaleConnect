# Sans Tailscale Inc. : Headscale et ton propre certificat

[English version](HEADSCALE.md)

TailscaleConnect s'appuie normalement sur trois choses gérées par l'entreprise Tailscale : le serveur de coordination
(inscription des appareils, clés), les noms `*.ts.net` et leurs certificats HTTPS.
[Headscale](https://github.com/juanfont/headscale) est un serveur de coordination libre que tu héberges toi-même,
avec les clients Tailscale habituels. Il ne délivre pas de certificats : `tailscale cert` et `tailscale serve --https`
y sont refusés. TailscaleConnect sait donc faire le HTTPS lui-même, avec un certificat pour un domaine à toi.

**Rien de tout ça n'est nécessaire tant que tu utilises le service de Tailscale.** Sans le réglage `certificat`, rien ne change.

## Ce qui a été testé

`linux/tests/tailscaleconnect/headscale/banc_headscale.sh` : un tailnet jetable dans Docker (Headscale 0.29.7, clients
Tailscale 1.106), le binaire de production sous sway sans affichage, 22 vérifications. Lancé avec une autorité jetable
et avec un vrai certificat joker Let's Encrypt : appareil autorisé, appareil refusé, en-têtes falsifiés, accès hors du
tailnet, appareil qui prend le nom d'un autre, `tailscaled` relancé, coupure, et une vraie session vidéo WebRTC dans
Chromium. **Pas testé** : un téléphone inscrit sur Headscale, et la bascule d'un tailnet existant.

## Mise en place

Les exemples utilisent `tc.example.com` ; prends un sous-domaine d'un domaine à toi.

1. **Headscale**, sur une machine toujours allumée : dans `config.yaml`, `dns.base_domain: tc.example.com` et
   `dns.magic_dns: true`. `server_url` doit porter un autre nom (par exemple `https://headscale.example.com`). Un PC
   appelé `bureau` s'appelle alors `bureau.tc.example.com`.
2. **Appareils** : `sudo tailscale up --login-server https://headscale.example.com` sur chaque ordinateur. Les applis
   Tailscale des téléphones acceptent aussi un autre serveur.
3. **Certificat**, par le DNS, donc sans rien ouvrir sur internet. Exemple avec
   [lego](https://go-acme.github.io/lego/) et Cloudflare (ou tout autre hébergeur DNS que lego connaît) :

   ```bash
   export CLOUDFLARE_DNS_API_TOKEN=…          # jeton limité au DNS de cette zone
   lego run --path ~/.local/share/tsc-cert -a --dns cloudflare -d '*.tc.example.com'
   ```

   Un certificat joker garde le nom de tes machines hors des registres publics. La même commande le renouvelle quand il
   le faut : à lancer chaque jour par un minuteur. L'hôte reprend les nouveaux fichiers tout seul, sans relance.
4. **`~/.config/tailscaleconnect/garde.json`** :

   ```json
   "certificat": {
     "fichier": "~/.local/share/tsc-cert/certificates/_.tc.example.com.crt",
     "cle": "~/.local/share/tsc-cert/certificates/_.tc.example.com.key"
   }
   ```

   La clé ne doit être lisible que par toi (`chmod 600`) et le certificat doit couvrir le nom du PC : sinon l'hôte dit
   pourquoi et ne publie rien.
5. **Appareils épinglés** : les identifiants changent sous Headscale, donc les appareils déjà connus sont refusés
   (`empreinte_differente` dans le journal). Mets de côté `~/.local/state/tailscaleconnect/empreintes.json` une fois ;
   chaque appareil autorisé est épinglé à nouveau au premier contact. À faire quand il n'y a que tes appareils sur le
   nouveau tailnet.
6. `systemctl --user restart tailscaleconnect`. Le lien, le QR code et la demande d'accord marchent comme avant.

Pour revenir : `tailscale up` vers le serveur de Tailscale, enlever `certificat`, mettre de nouveau `empreintes.json` de
côté, relancer.

## Pourquoi c'est sûr

- L'écoute se fait seulement sur les adresses de ce PC dans le tailnet **et** seulement sur l'interface du tailnet ; un
  paquet pour cette adresse arrivé par le Wi-Fi ou l'Ethernet reste sans réponse. Il faut une vraie interface de tailnet
  (pas `tailscaled` en mode userspace).
- Une fois déchiffrés, les octets passent sans être modifiés. L'adresse de l'appelant vient de la socket, jamais d'un
  en-tête, et passe par la même garde : `tailscale whois`, liste, épinglage, accord sur le PC.
- TLS 1.2 au minimum ; 32 connexions par appareil et 128 en tout au maximum.
