#!/usr/bin/env python3
"""TailscaleConnect : dessine l'icône des hôtes Windows et macOS (l'écran en pixels de la vitrine).

    uv run --with pillow python scripts/tailscaleconnect-icone.py"""
import io
import struct
from pathlib import Path

from PIL import Image, ImageDraw

RACINE = Path(__file__).resolve().parent.parent
N = 32                                   # grille de pixels
CLAIR, FONCE, BLANC = (72, 190, 140), (14, 40, 36), (244, 250, 246)
TRAME = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
# Écran, pied et socle : (x, y, largeur, hauteur) dans la grille.
ECRAN = [(8, 7, 16, 2), (8, 18, 16, 2), (6, 9, 2, 9), (24, 9, 2, 9), (14, 20, 4, 3), (10, 23, 12, 2)]
OMBRE = 1


def dessiner(cote):
    grand = Image.new('RGBA', (N, N))
    px = grand.load()
    for y in range(N):
        for x in range(N):
            t = min(1.0, max(0.0, (x * 0.35 + y) / (N * 1.2)))
            niveaux = 5                  # dégradé tramé, comme sur la vitrine
            v = t * niveaux
            v = (int(v) + (1 if v - int(v) > (TRAME[y % 4][x % 4] + 0.5) / 16 else 0)) / niveaux
            px[x, y] = tuple(round(a + (b - a) * v) for a, b in zip(CLAIR, FONCE)) + (255,)
    d = ImageDraw.Draw(grand)
    for couleur, dec in (((8, 26, 24, 255), OMBRE), (BLANC + (255,), 0)):
        for x, y, l, h in ECRAN:
            d.rectangle([x, y + dec, x + l - 1, y + dec + h - 1], fill=couleur)
    d.rectangle([8, 9, 23, 17], fill=(20, 66, 56, 255))
    for x, y in ((11, 11), (12, 11), (11, 12), (18, 14), (19, 14), (20, 14)):      # reflet
        px[x, y] = (72, 190, 140, 255)
    k = max(1, -(-cote * 4 // N))
    im = grand.resize((N * k, N * k), Image.NEAREST)
    masque = Image.new('L', im.size, 0)
    ImageDraw.Draw(masque).rounded_rectangle([0, 0, im.width - 1, im.height - 1], radius=im.width * 0.22, fill=255)
    im.putalpha(masque)
    return im.resize((cote, cote), Image.NEAREST if cote % N == 0 and cote >= 512 else Image.LANCZOS)


def png(im):
    b = io.BytesIO()
    im.save(b, 'PNG', optimize=True)
    return b.getvalue()


def ico(chemin, cotes):
    images = [png(dessiner(c)) for c in cotes]
    pos, tete, corps = 6 + 16 * len(cotes), struct.pack('<HHH', 0, 1, len(cotes)), b''
    for c, i in zip(cotes, images):
        tete += struct.pack('<BBBBHHII', c % 256, c % 256, 0, 0, 1, 32, len(i), pos + len(corps))
        corps += i
    chemin.write_bytes(tete + corps)


def icns(chemin, types):
    corps = b''.join(t + struct.pack('>I', len(d) + 8) + d for t, d in ((t, png(dessiner(c))) for t, c in types))
    chemin.write_bytes(b'icns' + struct.pack('>I', len(corps) + 8) + corps)


ico(RACINE / 'windows/Packaging/TailscaleConnect.ico', [16, 20, 24, 32, 48, 256])
icns(RACINE / 'macos/Packaging/TailscaleConnect.icns', [(b'ic07', 128), (b'ic08', 256), (b'ic09', 512)])
