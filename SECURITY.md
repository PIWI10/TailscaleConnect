# Security policy

TailscaleConnect is a remote desktop: whoever gets in controls the computer. Its security model:

- **Tailscale mode (default).** The host listens on `127.0.0.1` only and is published to the tailnet by
  `tailscale serve` over HTTPS. Requests are accepted only through `tailscaled` (root-owned relay), and only from
  devices on the allow-list (`~/.config/tailscaleconnect/garde.json`), identified with `tailscale whois` and pinned to
  their Tailscale StableID on first contact. By default every new connection needs an **Accept** on the PC.
- **Built-in HTTPS** (`certificat` in `garde.json`, for Headscale): replaces `tailscale serve`. It listens only on the
  tailnet addresses, bound to the tailnet interface; the caller's address comes from the socket, never from a header, and
  goes through the same guard. See [HEADSCALE.md](docs/tailscaleconnect/HEADSCALE.md).
- **LAN mode** (plain HTTP + token, inherited from TailRemote) is refused until `reseau_local` is set to `true`.
- **During a session**: red window border, notifications, journal (`~/.local/state/tailscaleconnect/journal.jsonl`),
  and `tailscaleconnect couper` closes everything and revokes approvals.
- **No telemetry**: no calls to tailremote.com unless `verifier_maj` is turned on.

## Supported versions

Only the latest commit on `main` and the latest release.

## Reporting a vulnerability

Please do not open a public issue. Use
[GitHub private vulnerability reporting](https://github.com/PIWI10/TailscaleConnect/security/advisories/new).
For vulnerabilities in TailRemote's own engine (WebRTC, HTTP server, encoders), please also report them upstream to
[TailRemote](https://github.com/LewisOrton/tailremote/security/advisories/new).

Never attach memory dumps or logs that contain device names, tailnet names or IP addresses to a public issue.
