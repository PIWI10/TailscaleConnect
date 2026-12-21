# Without Tailscale Inc.: Headscale and your own certificate

[Version française](HEADSCALE.fr.md)

TailscaleConnect normally relies on three things run by Tailscale Inc.: the coordination server (device sign-in and
keys), the `*.ts.net` names and their HTTPS certificates. [Headscale](https://github.com/juanfont/headscale) is an
open-source coordination server you host yourself, used with the ordinary Tailscale clients. It does not issue
certificates: `tailscale cert` and `tailscale serve --https` are refused there. So TailscaleConnect can do the HTTPS
itself, with a certificate for a domain you own.

**You do not need any of this while you use Tailscale's own service.** Without the `certificat` setting, nothing changes.

## What was tested

`linux/tests/tailscaleconnect/headscale/banc_headscale.sh`: a disposable tailnet in Docker (Headscale 0.29.7,
Tailscale 1.106 clients), the production binary under headless sway, 22 checks. Run with a throwaway authority and with
a real Let's Encrypt wildcard certificate: allowed device, refused device, forged headers, access from outside the
tailnet, a device taking another one's name, `tailscaled` restarted, cut-off, and a real WebRTC video session in Chromium.
**Not tested**: a phone enrolled in Headscale, and moving an existing tailnet over.

## Setup

The examples use `tc.example.com`; use a subdomain of a domain you own.

1. **Headscale**, on a machine that is always on: in `config.yaml`, set `dns.base_domain: tc.example.com` and
   `dns.magic_dns: true`. `server_url` must use another name (for example `https://headscale.example.com`). A PC called
   `office` then gets the name `office.tc.example.com`.
2. **Devices**: `sudo tailscale up --login-server https://headscale.example.com` on each computer. The Tailscale phone
   apps can also use another server.
3. **Certificate**, by DNS so that nothing is exposed to the internet. Example with
   [lego](https://go-acme.github.io/lego/) and Cloudflare (any DNS provider lego supports works):

   ```bash
   export CLOUDFLARE_DNS_API_TOKEN=…          # token limited to DNS edits on that zone
   lego run --path ~/.local/share/tsc-cert -a --dns cloudflare -d '*.tc.example.com'
   ```

   A wildcard keeps your machine names out of the public Certificate Transparency logs. The same command renews it when
   needed: run it daily from a timer. The host picks up the new files by itself, without a restart.
4. **`~/.config/tailscaleconnect/garde.json`**:

   ```json
   "certificat": {
     "fichier": "~/.local/share/tsc-cert/certificates/_.tc.example.com.crt",
     "cle": "~/.local/share/tsc-cert/certificates/_.tc.example.com.key"
   }
   ```

   The key must be readable by you only (`chmod 600`), and the certificate must cover the PC's name: otherwise the host
   says why and does not publish.
5. **Device pins**: stable IDs are different under Headscale, so devices approved before are refused
   (`empreinte_differente` in the journal). Move `~/.local/state/tailscaleconnect/empreintes.json` away once; each
   allowed device is pinned again on first contact. Do it while only your own devices are on the new tailnet.
6. `systemctl --user restart tailscaleconnect`. The link, the QR code and the approval prompt work as usual.

To go back: `tailscale up` with Tailscale's server, remove `certificat`, move `empreintes.json` away again, restart.

## How it stays safe

- It listens only on this PC's tailnet addresses **and** only on the tailnet interface; packets for that address that
  arrive over Wi-Fi or Ethernet get no answer. It needs a real tailnet interface (not `tailscaled` in userspace mode).
- After decryption, bytes are passed on untouched. The caller's address comes from the socket, never from a header, and
  goes through the same guard: `tailscale whois`, allow-list, pin, Accept on the PC.
- TLS 1.2 or later; at most 32 connections per device, 128 in total.
