# Machine d'essai du banc Headscale : de quoi faire tourner l'hôte (sway sans affichage) et le visiteur (Chromium).
# Le binaire et la page du dépôt sont montés par banc_headscale.sh, pas copiés ici.
FROM archlinux:base
RUN pacman -Syu --noconfirm --needed \
      openssl curl wayland libpipewire wl-clipboard libnotify tailscale iptables iproute2 \
      sway foot mpv ttf-dejavu libva intel-media-driver mesa \
      chromium python python-pip procps-ng jq
RUN pip install --break-system-packages --no-cache-dir playwright
# sway demande CAP_SYS_NICE par ses droits de fichier : le noyau refuse alors de le lancer dans un conteneur.
RUN setcap -r /usr/bin/sway
