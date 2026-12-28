#!/usr/bin/env bash
# TailscaleConnect — installation pour l'utilisateur courant, sans root.
#
#   linux/packaging/tailscaleconnect/installer.sh
#
# Compile en Release, copie le binaire et la page dans ~/.local/opt/tailscaleconnect, crée la commande
# ~/.local/bin/tailscaleconnect et le service utilisateur tailscaleconnect.service SANS l'activer : TailscaleConnect ne
# tourne que quand on le lance (`tailscaleconnect up` ou `systemctl --user start tailscaleconnect`), sauf si on allume
# « Lancer au démarrage » dans le widget. Une réinstallation garde ce choix.
set -euo pipefail

# La règle de tsc_langue.c : français si le système est en français, anglais sinon.
langue=${TSCONNECT_LANGUE:-}
if [ -z "$langue" ]; then
  langue=${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}
  case "$langue" in ""|C|C.*|POSIX) ;; *) langue=${LANGUAGE:-$langue} ;; esac
fi
case "$langue" in fr|fr[_.@:-]*) langue=fr ;; *) langue=en ;; esac
t() { if [ "$langue" = fr ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }      # t <anglais> <français>

RACINE=$(cd "$(dirname "$0")/../../.." && pwd)
DEST="$HOME/.local/opt/tailscaleconnect"
UNITE="$HOME/.config/systemd/user/tailscaleconnect.service"

cmake -S "$RACINE/linux" -B "$RACINE/linux/build" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$RACINE/linux/build" >/dev/null
ctest --test-dir "$RACINE/linux/build" --output-on-failure >/dev/null

mkdir -p "$DEST" "$HOME/.local/bin" "$(dirname "$UNITE")"
install -m 755 "$RACINE/linux/build/tailscaleconnect" "$DEST/tailscaleconnect.nouveau"
mv -f "$DEST/tailscaleconnect.nouveau" "$DEST/tailscaleconnect"
rm -rf "$DEST/web"
cp -a "$RACINE/web" "$DEST/web"
ln -sfn "$DEST/tailscaleconnect" "$HOME/.local/bin/tailscaleconnect"

cat > "$UNITE" <<EOF
[Unit]
Description=TailscaleConnect (remote desktop over Tailscale)
After=graphical-session.target pipewire.service wireplumber.service
PartOf=graphical-session.target

[Service]
Type=simple
ExecStart=$DEST/tailscaleconnect up
Restart=on-failure
RestartSec=5
TimeoutStopSec=10
NoNewPrivileges=yes

[Install]
WantedBy=graphical-session.target
EOF
systemctl --user daemon-reload

# Widget de barre Omarchy et raccourci de coupure (voir widget-install.sh).
"$RACINE/linux/packaging/tailscaleconnect/widget-install.sh" "$RACINE/omarchy/piwi.tailscaleconnect" "$HOME/.local/bin/tailscaleconnect"

t "TailscaleConnect installed: $DEST
  start      : tailscaleconnect up            (or systemctl --user start tailscaleconnect)
  state      : tailscaleconnect guard
  disconnect : tailscaleconnect disconnect
  settings   : ~/.config/tailscaleconnect/garde.json (created on first start, no device allowed)" \
  "TailscaleConnect installé : $DEST
  lancer   : tailscaleconnect up            (ou systemctl --user start tailscaleconnect)
  état     : tailscaleconnect garde
  couper   : tailscaleconnect couper
  réglages : ~/.config/tailscaleconnect/garde.json (créé au premier lancement, aucun appareil autorisé)"
