import QtQuick
import Quickshell
import Quickshell.Io

// TailscaleConnect (bureau à distance, ~/Projects/tailscaleconnect) : état lu par `tailscaleconnect garde --json`, actions
// passées en tableaux d'arguments (jamais par un shell). Toutes les 30 s panneau fermé, toutes les
// 2 s panneau ouvert, demande en attente ou session ouverte, pour qu'une demande apparaisse vite.
Item {
  id: root

  property bool watching: false         // panneau ouvert
  property bool installed: true
  property bool running: false
  property int sessions: 0
  property var devices: []              // appareils autorisés : { nom, controle }
  property var seen: []                 // appareils vus : { nom, ip, etat, connecte, autorise, reste_s }
  property string lastError: ""
  property bool autostart: false        // service activé : lancé à l'ouverture de session
  // Lien de connexion et son QR code (`tailscaleconnect lien --json`), lus à l'ouverture du panneau.
  // demoUrl non vide : le QR encode ce lien fictif (captures du README).
  property string demoUrl: ""
  property string linkUrl: ""
  property int qrSize: 0
  property string qrModules: ""
  property string linkReason: ""
  // Autres ordinateurs du tailnet et ceux où TailscaleConnect tourne (`tailscaleconnect appareils --json` :
  // simple essai TCP sur le port 7443, qui n'atteint pas la garde de l'autre PC).
  property var computers: []
  readonly property bool busy: actionProcess.running

  readonly property var pending: {
    var out = []
    for (var i = 0; i < seen.length; i++) if (seen[i].etat === "en_attente") out.push(seen[i])
    return out
  }
  readonly property var connected: {
    var out = []
    for (var i = 0; i < seen.length; i++) if (seen[i].connecte === true) out.push(seen[i])
    return out
  }

  function clean(value, max) {
    return String(value === undefined || value === null ? "" : value).replace(/[\u0000-\u001f<>&]/g, "").slice(0, max || 64)
  }

  function parse(text) {
    var data
    try { data = JSON.parse(String(text || "")) } catch (e) { data = null }
    if (!data || typeof data !== "object") { running = false; sessions = 0; seen = []; return }
    running = data.actif === true
    var etat = running && data.etat && typeof data.etat === "object" ? data.etat : {}
    sessions = Math.max(0, Math.min(99, parseInt(etat.sessions) || 0))
    var d = [], v = []
    var app = Array.isArray(etat.appareils) ? etat.appareils.slice(0, 32) : []
    for (var i = 0; i < app.length; i++) d.push({ nom: clean(app[i].nom), controle: app[i].controle !== false })
    var vus = Array.isArray(etat.vus) ? etat.vus.slice(0, 32) : []
    for (var j = 0; j < vus.length; j++) {
      v.push({
        nom: clean(vus[j].nom), ip: clean(vus[j].ip, 48), etat: clean(vus[j].etat, 16),
        connecte: vus[j].connecte === true, autorise: vus[j].autorise === true,
        reste_s: Math.max(0, parseInt(vus[j].reste_s) || 0)
      })
    }
    devices = d
    seen = v
  }

  function refresh() {
    if (stateProcess.running) return
    stateProcess.running = true
  }

  function parseLink(text) {
    var data
    try { data = JSON.parse(String(text || "")) } catch (e) { data = null }
    var size = data ? parseInt(data.taille) || 0 : 0
    var modules = data ? String(data.modules || "") : ""
    var url = data ? String(data.url || "") : ""
    var ok = !!data && data.pret === true && size >= 21 && size <= 57 && modules.length === size * size &&
             /^[01]+$/.test(modules) && /^https:\/\/[A-Za-z0-9.:-]{1,253}$/.test(url)
    linkUrl = ok ? url : ""
    qrSize = ok ? size : 0
    qrModules = ok ? modules : ""
    linkReason = ok ? "" : clean(data && data.raison ? data.raison : "lien indisponible", 120)
  }

  function refreshLink() {
    if (linkProcess.running) return
    linkProcess.command = demoUrl !== "" ? ["tailscaleconnect", "lien", "--json", "--url", demoUrl]
                                         : ["tailscaleconnect", "lien", "--json"]
    linkProcess.running = true
  }

  function parseComputers(text) {
    var data
    try { data = JSON.parse(String(text || "")) } catch (e) { data = null }
    var list = data && Array.isArray(data.appareils) ? data.appareils.slice(0, 64) : []
    var out = []
    for (var i = 0; i < list.length; i++) {
      var a = list[i] || {}
      var ip = String(a.ip || ""), url = String(a.url || "")
      if (!/^\d{1,3}(\.\d{1,3}){3}$/.test(ip)) continue
      out.push({
        nom: clean(a.nom), os: clean(a.os, 16), ip: ip, actif: a.actif === true,
        url: /^https:\/\/[A-Za-z0-9.-]{1,253}:7443$/.test(url) ? url : ""
      })
    }
    computers = out
  }

  function refreshComputers() {
    if (computersProcess.running) return
    computersProcess.running = true
  }

  // Ouvre la page d'un autre PC dans le navigateur ; l'URL a déjà été vérifiée par parseComputers.
  function connectTo(url) {
    if (/^https:\/\/[A-Za-z0-9.-]{1,253}:7443$/.test(String(url))) Quickshell.execDetached(["xdg-open", String(url)])
  }

  // L'écran d'un autre PC en direct, sans rien y toucher ni couper celui qui s'en sert (fenêtre à part).
  function watch(url) {
    if (/^https:\/\/[A-Za-z0-9.-]{1,253}:7443$/.test(String(url))) Quickshell.execDetached(["tailscaleconnect", "regarder", String(url)])
  }

  function copyLink() { if (linkUrl !== "") Quickshell.execDetached(["wl-copy", "--", linkUrl]) }

  function run(args) {
    if (actionProcess.running) return
    lastError = ""
    actionProcess.command = args
    actionProcess.running = true
  }

  function start() { run(["systemctl", "--user", "start", "tailscaleconnect"]) }
  function stop() { run(["systemctl", "--user", "stop", "tailscaleconnect"]) }
  function setAutostart(on) { run(["systemctl", "--user", on ? "enable" : "disable", "tailscaleconnect"]) }
  function refreshAutostart() { if (!autostartProcess.running) autostartProcess.running = true }
  function cutAll() { run(["tailscaleconnect", "couper"]) }
  function accept(name) { if (/^[A-Za-z0-9._-]{1,63}$/.test(name)) run(["tailscaleconnect", "accepter", name]) }
  function refuse(name) { if (/^[A-Za-z0-9._-]{1,63}$/.test(name)) run(["tailscaleconnect", "refuser", name]) }

  Process {
    id: stateProcess
    running: false
    command: ["tailscaleconnect", "garde", "--json"]
    stdout: StdioCollector { id: stateOut; waitForEnd: true }
    onExited: function(exitCode) {
      if (exitCode === 127) { root.installed = false; root.running = false; return }
      root.installed = true
      root.parse(stateOut.text)
    }
  }

  Process {
    id: linkProcess
    running: false
    command: []
    stdout: StdioCollector { id: linkOut; waitForEnd: true }
    onExited: function(exitCode) { if (exitCode !== 127) root.parseLink(linkOut.text) }
  }

  Process {
    id: computersProcess
    running: false
    command: ["tailscaleconnect", "appareils", "--json"]
    stdout: StdioCollector { id: computersOut; waitForEnd: true }
    onExited: function(exitCode) { if (exitCode === 0) root.parseComputers(computersOut.text) }
  }

  Process {
    id: autostartProcess
    running: false
    command: ["systemctl", "--user", "is-enabled", "tailscaleconnect"]
    stdout: StdioCollector { id: autostartOut; waitForEnd: true }
    onExited: function(exitCode) { root.autostart = String(autostartOut.text || "").trim() === "enabled" }
  }

  onWatchingChanged: if (watching) { refreshLink(); refreshComputers(); refreshAutostart() }
  onDemoUrlChanged: refreshLink()

  Process {
    id: actionProcess
    running: false
    command: []
    stderr: StdioCollector { id: actionErr; waitForEnd: true }
    onExited: function(exitCode) {
      if (exitCode !== 0) root.lastError = String(actionErr.text || "").trim().slice(0, 160)
      // Laisser au service le temps de démarrer ou de s'arrêter avant de relire l'état.
      refreshSoon.restart()
      root.refreshAutostart()
    }
  }

  Timer {
    id: refreshSoon
    interval: 1200
    onTriggered: root.refresh()
  }

  Timer {
    interval: (root.watching || root.pending.length > 0 || root.sessions > 0) ? 2000 : 30000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }
}
