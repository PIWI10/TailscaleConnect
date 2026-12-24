#!/bin/sh
# TailscaleConnect, CI et banc Linux Mint seulement : imite la commande `tailscale` dans un conteneur sans tailnet.
# Installé en /usr/bin/tailscale (root, 0755) par le workflow de publication, jamais sur un vrai poste.
case "$1" in
    status)
        printf '%s\n' '{"BackendState":"Running","Self":{"HostName":"banc","DNSName":"banc.example.ts.net.","TailscaleIPs":["100.64.0.1"]},"Peer":{}}'
        ;;
    serve) exit 0 ;;
    *) exit 1 ;;
esac
