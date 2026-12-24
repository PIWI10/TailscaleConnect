# Banc Linux Mint 22 : outils de compilation, serveur X virtuel et bureau Cinnamon complet.
FROM linuxmintd/mint22-amd64
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
 build-essential cmake ninja-build pkg-config python3 libwayland-dev wayland-protocols libpipewire-0.3-dev libssl-dev libsystemd-dev libei-dev \
 libx11-dev libxext-dev libxrandr-dev libxtst-dev libxfixes-dev libxdamage-dev \
 xvfb xclip x11-utils xdotool imagemagick xterm x11-xkb-utils xkb-data cinnamon muffin xed libnotify-bin dbus-x11 dpkg-dev curl jq iproute2 \
 libopenh264-7 libx264-164 tesseract-ocr zbar-tools python3-gi gir1.2-gtk-3.0 gir1.2-xapp-1.0 librsvg2-common chromium python3-numpy python3-pil python3-pip
RUN pip install --break-system-packages --no-cache-dir -q playwright
RUN id -u 1000 >/dev/null 2>&1 || useradd -m -u 1000 banc
COPY --chown=root:root --chmod=755 faux_tailscale.sh /usr/bin/tailscale
