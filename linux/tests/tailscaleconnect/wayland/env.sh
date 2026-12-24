# Environnement commun aux deux bureaux. BUREAU=gnome|kde vient du conteneur.
export HOME=/tmp/h XDG_RUNTIME_DIR=/tmp/r XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=wayland-0 LANG=C.UTF-8 NO_AT_BRIDGE=1
export DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/r/bus
case "$BUREAU" in gnome) export XDG_CURRENT_DESKTOP=GNOME LIBGL_ALWAYS_SOFTWARE=1 ;; kde) export XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 ;; esac
export TSCONNECT_BANC_WHOIS="100.64.0.9=telephone-test/id-tel" TSCONNECT_BANC_SELF="atelier|atelier.exemple.ts.net"
