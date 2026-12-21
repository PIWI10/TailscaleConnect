/* TailscaleConnect : rend l'hôte joignable sur le tailnet, par `tailscale serve` (Tailscale Inc.) ou, si
 * garde.json donne un certificat, par le relais HTTPS intégré (Headscale). Mêmes retours que tr_tailscale_serve_*. */
#pragma once

#include <stddef.h>
#include <stdint.h>

int tsconnect_publier(uint16_t port_local, uint16_t port_https, char *err, size_t cap);
int tsconnect_depublier(uint16_t port_https);
