"""TailscaleConnect : la fenêtre d'accord et le bandeau rouge, affichés pour de vrai sur le bureau de la machine d'essai.

    python tests/windows/test_fenetres.py --host chemin/tailscaleconnect-http-test.exe --images dossier"""
import ctypes
import os
import queue
import subprocess
import sys
import threading
import time
import unittest
from ctypes import wintypes
from pathlib import Path

from PIL import ImageGrab


def option(nom):
    i = sys.argv.index(nom)
    v = Path(sys.argv[i + 1])
    del sys.argv[i:i + 2]
    return v


EXE, IMAGES = option('--host'), option('--images')
IMAGES.mkdir(parents=True, exist_ok=True)
u = ctypes.WinDLL('user32', use_last_error=True)
u.SetProcessDpiAwarenessContext.argtypes = [ctypes.c_void_p]
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
u.FindWindowW.restype = wintypes.HWND
u.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
u.SendMessageW.restype = ctypes.c_ssize_t
u.SendMessageW.argtypes = u.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
u.IsWindowVisible.argtypes = [wintypes.HWND]
u.GetWindowLongW.argtypes = [wintypes.HWND, ctypes.c_int]
u.WindowFromPoint.restype = u.GetAncestor.restype = wintypes.HWND
u.WindowFromPoint.argtypes = [wintypes.POINT]
u.GetAncestor.argtypes = [wintypes.HWND, wintypes.UINT]
OUI, NON = 6, 7
WM_COMMAND, DM_GETDEFID, GWL_EXSTYLE, WS_EX_TOPMOST = 0x111, 0x400, -20, 8


class Fenetres(unittest.TestCase):
    LANGUE, TITRE = 'en', 'TailscaleConnect: access request'

    def setUp(self):
        self.p = subprocess.Popen([str(EXE), '--fenetres'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                                  env={**os.environ, 'TSCONNECT_LANGUE': self.LANGUE})
        self.lignes = queue.Queue()
        threading.Thread(target=lambda: [self.lignes.put(l.strip()) for l in self.p.stdout], daemon=True).start()

    def tearDown(self):
        self.p.stdin.close()
        self.assertEqual(self.p.wait(10), 0)
        self.p.stdout.close()

    def dire(self, ligne):
        self.p.stdin.write(ligne + '\n')
        self.p.stdin.flush()

    def trouver(self, classe, titre, presente=True):
        for _ in range(100):
            w = u.FindWindowW(classe, titre)
            if bool(w and u.IsWindowVisible(w)) == presente:
                return w
            time.sleep(0.05)
        self.fail(f'fenêtre {classe or titre} : présente={not presente}')

    def cadre(self, w):
        r = wintypes.RECT()
        self.assertTrue(u.GetWindowRect(w, ctypes.byref(r)))
        return r.left, r.top, r.right, r.bottom

    def verifier_visible(self, w):
        """Ce que l'utilisateur voit au centre de la fenêtre est bien elle, pas une autre posée devant."""
        g, h, d, b = self.cadre(w)
        vue = u.GetAncestor(u.WindowFromPoint(wintypes.POINT((g + d) // 2, (h + b) // 2)), 2)
        self.assertEqual(vue, w, 'une autre fenêtre est devant')

    def test_demande(self):
        titre = self.TITRE
        for bouton, reponse in ((OUI, 'oui'), (NON, 'non')):
            self.dire('demande')
            w = self.trouver(None, titre)
            time.sleep(0.5)
            ImageGrab.grab(self.cadre(w)).save(IMAGES / f'demande-{self.LANGUE}.png')
            self.assertEqual(u.SendMessageW(w, DM_GETDEFID, 0, 0) & 0xFFFF, NON, 'le bouton par défaut doit être Non')
            self.assertTrue(u.GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST)
            self.verifier_visible(w)
            self.assertTrue(self.lignes.empty())
            u.PostMessageW(w, WM_COMMAND, bouton, 0)
            self.assertEqual(self.lignes.get(timeout=5), reponse)
            self.trouver(None, titre, False)

    def test_repondu_par_la_commande(self):
        titre = self.TITRE
        self.dire('demande')
        self.trouver(None, titre)
        self.dire('repondu')
        self.trouver(None, titre, False)
        self.assertEqual(self.lignes.get(timeout=5), 'rien')

    def test_bandeau(self):
        self.dire('session')
        w = self.trouver('TailscaleConnectBandeau', None)
        time.sleep(0.5)
        g, h, d, b = self.cadre(w)
        ImageGrab.grab((max(0, g - 60), 0, d + 60, b + 60)).save(IMAGES / f'bandeau-{self.LANGUE}.png')
        self.assertEqual(h, 0)
        self.verifier_visible(w)
        self.assertTrue(u.GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST)
        self.assertEqual(ImageGrab.grab((g + 3, h + 3, g + 4, h + 4)).convert('RGB').getpixel((0, 0)), (0xe5, 0x48, 0x4d))
        u.SetCursorPos((g + d) // 2, (h + b) // 2)          # un vrai clic
        u.mouse_event(2, 0, 0, 0, 0)
        u.mouse_event(4, 0, 0, 0, 0)
        self.assertEqual(self.lignes.get(timeout=5), 'couper')
        self.dire('fin')
        self.trouver('TailscaleConnectBandeau', None, False)
        self.dire('session')                                # une deuxième session réaffiche le bandeau
        self.trouver('TailscaleConnectBandeau', None)


class FenetresEnFrancais(Fenetres):
    LANGUE, TITRE = 'fr', "TailscaleConnect : demande d'accès"


if __name__ == '__main__':
    unittest.main(verbosity=2)
