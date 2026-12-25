# Banc GNOME et KDE : les deux bureaux sans écran, leurs portails, PipeWire et un Chromium pour jouer le visiteur.
FROM archlinux:base
RUN pacman -Syu --noconfirm --needed gnome-shell mutter xdg-desktop-portal-gnome gnome-text-editor \
 kwin xdg-desktop-portal-kde kwrite plasma-workspace plasma-desktop \
 pipewire wireplumber xdg-desktop-portal xdg-desktop-portal-gtk libei x264 mesa vulkan-swrast wl-clipboard libnotify \
 chromium python python-numpy python-pillow python-pip python-gobject python-dbus iproute2 procps-ng curl jq ttf-dejavu noto-fonts-emoji imagemagick gtk3 librsvg libayatana-appindicator zbar tesseract tesseract-data-eng && \
 pip install --break-system-packages --no-cache-dir -q playwright && useradd -m -u 1000 banc && yes | pacman -Scc >/dev/null 2>&1; true
COPY --chown=root:root --chmod=755 faux_tailscale.sh /usr/bin/tailscale
# KWin porte une capacité (priorité temps réel) que le conteneur refuse.
RUN setcap -r /usr/bin/kwin_wayland
