#!/usr/bin/env bash
# TailscaleConnect : paquet .deb (Linux Mint 22+, Ubuntu 24.04+, Debian 13+).
#   deb.sh <programme compilé> <version> [dossier de sortie]
# Le programme est à compiler sur la plus ancienne distribution visée. Rien n'est lancé ni activé à l'installation.
set -euo pipefail
RACINE=$(cd "$(dirname "$0")/../../.." && pwd)
PROGRAMME=$1 VERSION=${2#v} SORTIE=${3:-.}
[[ -x "$PROGRAMME" && "$VERSION" =~ ^[0-9][A-Za-z0-9.+~-]*$ ]] || { echo "Usage : deb.sh <programme> <version> [dossier]" >&2; exit 2; }
ARCH=$(dpkg --print-architecture)
TMP=$(mktemp -d)
trap 'rm -rf "${TMP:?}"' EXIT
P=$TMP/p

install -Dm755 "$PROGRAMME" "$P/usr/bin/tailscaleconnect"
strip --strip-all "$P/usr/bin/tailscaleconnect"
install -dm755 "$P/usr/share/tailscaleconnect"
cp -a "$RACINE/web" "$P/usr/share/tailscaleconnect/web"
install -Dm644 "$RACINE/web/icon.svg" "$P/usr/share/icons/hicolor/scalable/apps/tailscaleconnect.svg"
install -Dm644 "$RACINE/linux/packaging/tailscaleconnect/tailscaleconnect.desktop" "$P/usr/share/applications/tailscaleconnect.desktop"
install -Dm755 "$RACINE/linux/packaging/tailscaleconnect/menu.sh" "$P/usr/share/tailscaleconnect/menu.sh"
install -Dm644 "$RACINE/LICENSE" "$P/usr/share/doc/tailscaleconnect/copyright"
install -Dm644 "$RACINE/linux/packaging/tailscaleconnect/tailscaleconnect.service" "$P/usr/lib/systemd/user/tailscaleconnect.service"

mkdir -p "$TMP/s/debian"
printf 'Source: tailscaleconnect\n\nPackage: tailscaleconnect\nArchitecture: %s\n' "$ARCH" > "$TMP/s/debian/control"
LIBS=$(cd "$TMP/s" && dpkg-shlibdeps -O "$P/usr/bin/tailscaleconnect" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')
[[ -n "$LIBS" ]] || { echo "Dépendances introuvables (dpkg-shlibdeps)" >&2; exit 1; }

install -dm755 "$P/DEBIAN"
cat > "$P/DEBIAN/control" <<EOF
Package: tailscaleconnect
Version: $VERSION
Section: net
Priority: optional
Architecture: $ARCH
Maintainer: PIWI10 <150927871+PIWI10@users.noreply.github.com>
Homepage: https://github.com/PIWI10/TailscaleConnect
Installed-Size: $(du -sk "$P" | cut -f1)
Depends: $LIBS, curl, jq, libcurl4t64 | libcurl4, libxkbcommon0, libwayland-cursor0, libcairo2, libpango-1.0-0, libpangocairo-1.0-0, libnotify-bin, xclip, wl-clipboard, libx264-164 | libx264-165 | libopenh264-7
Recommends: tailscale, libva2, libva-drm2, mesa-va-drivers, xdg-desktop-portal
Description: Remote desktop over Tailscale, with your say-so
 Your desktop in any browser of your tailnet. Devices must be on an
 allow-list and be accepted on this computer. Fork of TailRemote (AGPL-3.0).
EOF
mkdir -p "$SORTIE"
dpkg-deb --build --root-owner-group -Zxz -z9 "$P" "$SORTIE/tailscaleconnect_${VERSION}_${ARCH}.deb"
