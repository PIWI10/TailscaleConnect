# TailscaleConnect, banc d'essai : service de notifications factice, sur un bus D-Bus à part. Écrit chaque événement (JSON) sur sa
# sortie ; « clic <action> » sur son entrée répond à la dernière notification à boutons.
import json, sys, threading
import dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

DBusGMainLoop(set_as_default=True)
I = "org.freedesktop.Notifications"
def dire(**k): print(json.dumps(k), flush=True)

class Bureau(dbus.service.Object):
    n, derniere = 0, 0
    @dbus.service.method(I, in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, remplace, icone, titre, corps, actions, indices, delai):
        Bureau.n += 1
        if actions: Bureau.derniere = Bureau.n
        dire(quoi="affiche", n=Bureau.n, titre=str(titre), corps=str(corps), actions=[str(a) for a in actions[::2]])
        return dbus.UInt32(Bureau.n)
    @dbus.service.method(I, in_signature="u")
    def CloseNotification(self, n): dire(quoi="fermee", n=int(n)); self.NotificationClosed(n, 3)
    @dbus.service.method(I, out_signature="as")
    def GetCapabilities(self): return ["actions", "body"]
    @dbus.service.method(I, out_signature="ssss")
    def GetServerInformation(self): return ("banc", "banc", "1", "1.2")
    @dbus.service.signal(I, signature="us")
    def ActionInvoked(self, n, a): pass
    @dbus.service.signal(I, signature="uu")
    def NotificationClosed(self, n, r): pass

bus = dbus.SessionBus()
nom = dbus.service.BusName(I, bus)
b = Bureau(bus, "/org/freedesktop/Notifications")
def cliquer(a): b.ActionInvoked(dbus.UInt32(Bureau.derniere), a); b.NotificationClosed(dbus.UInt32(Bureau.derniere), 2)
def lire():
    for l in sys.stdin:
        m = l.split()
        if m[:1] == ["clic"]: GLib.idle_add(cliquer, m[1])
threading.Thread(target=lire, daemon=True).start()
dire(quoi="pret")
GLib.MainLoop().run()
