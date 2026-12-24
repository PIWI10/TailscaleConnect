#!/usr/bin/env bash
# Pose la petite appli (fenêtre et icône) dans un dossier d'installation.   installer-appli.sh <racine du paquet>
# Commun au .deb, au paquet Arch et au banc Linux Mint.
set -euo pipefail
ICI=$(cd "$(dirname "$0")" && pwd); RACINE=$(cd "$ICI/../../.." && pwd); P=$1
install -Dm755 "$ICI/appli.py" "$P/usr/share/tailscaleconnect/appli.py"
install -Dm755 "$ICI/menu.sh" "$P/usr/share/tailscaleconnect/menu.sh"
install -dm755 "$P/usr/bin"; ln -sfn ../share/tailscaleconnect/appli.py "$P/usr/bin/tailscaleconnect-appli"
install -Dm644 "$ICI/tailscaleconnect.desktop" "$P/usr/share/applications/tailscaleconnect.desktop"
I=$P/usr/share/icons/hicolor/scalable/apps
install -Dm644 "$RACINE/web/icon.svg" "$I/tailscaleconnect.svg"
# La même avec une pastille : quelqu'un demande l'accès (ambre), quelqu'un est connecté (rouge).
for e in "demande #f0b45a" "session #e5484d"; do
    sed "s|</svg>|<circle cx=\"200\" cy=\"56\" r=\"50\" fill=\"${e#* }\" stroke=\"#fff\" stroke-width=\"10\"/></svg>|" "$RACINE/web/icon.svg" > "$I/tailscaleconnect-${e%% *}.svg"
    chmod 644 "$I/tailscaleconnect-${e%% *}.svg"
done
