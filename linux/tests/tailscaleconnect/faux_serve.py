# TailscaleConnect, banc d'essai : imite `tailscale serve` en local.
# Usage : faux_serve.py <autorité MagicDNS:443x> <IP du visiteur> <port d'écoute> [port de l'hôte]
# Écoute sur 127.0.0.1 seulement et pose Host / Origin / X-Forwarded-For comme Tailscale.
# Seul le binaire tailscaleconnect-banc accepte ce relais (le vrai n'accepte que tailscaled, root).
import http.client, http.server, socketserver, sys
AMONT = ("127.0.0.1", int(sys.argv[4]) if len(sys.argv) > 4 else 17442)
AUTORITE = sys.argv[1]          # ex. mon-pc.tailnet-exemple.ts.net:7443
IP_VISITEUR = sys.argv[2]       # ex. 100.64.0.9
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def _relaye(self):
        n = int(self.headers.get("Content-Length") or 0)
        corps = self.rfile.read(n) if n else None
        ent = {k: v for k, v in self.headers.items() if k.lower() not in ("host", "origin", "connection", "x-forwarded-for")}
        ent["Host"] = AUTORITE
        ent["X-Forwarded-For"] = IP_VISITEUR
        if self.headers.get("Origin"): ent["Origin"] = "https://" + AUTORITE.split(":")[0] + (":" + AUTORITE.split(":")[1] if ":" in AUTORITE else "")
        c = http.client.HTTPConnection(*AMONT, timeout=120)
        c.request(self.command, self.path, body=corps, headers=ent)
        r = c.getresponse(); data = r.read()
        self.send_response(r.status)
        for k, v in r.getheaders():
            if k.lower() not in ("transfer-encoding", "connection", "content-length"): self.send_header(k, v)
        self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
    do_GET = do_POST = do_DELETE = do_PUT = do_PATCH = _relaye
    def log_message(self, *a): pass
class S(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True
S(("127.0.0.1", int(sys.argv[3]) if len(sys.argv) > 3 else 18443), H).serve_forever()
