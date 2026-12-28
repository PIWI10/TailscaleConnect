import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Widgets
import qs.Commons
import qs.Commons as Commons

import "Icons.js" as Icons

// Popup « Tailscale + TailscaleConnect » en verre sombre (même langage que piwi.nordvpn-glass) :
// état du tailnet, bureau à distance TailscaleConnect (demandes d'accès, sessions, tout couper),
// machines du tailnet. Fond opaque ; tout le texte venant des commandes est en PlainText.
// Les réglages avancés (nœud de sortie, Mullvad, comptes) restent dans le panneau d'origine.
PopupWindow {
  id: root

  required property Item anchorItem
  required property QtObject bar
  property var owner: null
  property bool open: false
  property var tailscale: null
  property var tailscaleconnect: null

  signal advancedRequested()

  // Textes : i18n/en.json et i18n/fr.json, dans la langue choisie sous Omarchy (anglais par défaut).
  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  readonly property string sans: "Adwaita Sans"
  readonly property color onColor: "#5ccf99"
  readonly property color redColor: "#e5484d"
  readonly property int margin: Style.gapsOut
  readonly property var anchorWindow: anchorItem ? anchorItem.QsWindow.window : null

  // Mode démo (captures du README) : fichier ~/.config/tailscaleconnect/demo contenant « 1 », lu au
  // démarrage du shell. Nom du PC, adresse et machines deviennent fictifs ; rien d'autre ne change.
  FileView {
    id: demoFile
    path: Quickshell.env("HOME") + "/.config/tailscaleconnect/demo"
    blockLoading: true
    watchChanges: false
    printErrors: false
  }
  readonly property bool demo: String(demoFile.text() || "").trim() === "1"
  readonly property var demoMachines: [
    { DisplayName: strings.t("demo.desktop"), OS: "windows", Online: true, TailscaleIPs: ["100.64.0.5"] },
    { DisplayName: "nas", OS: "linux", Online: true, TailscaleIPs: ["100.64.0.2"] },
    { DisplayName: "pixel-demo", OS: "android", Online: true, TailscaleIPs: ["100.64.0.3"] },
    { DisplayName: "macbook", OS: "macOS", Online: false, TailscaleIPs: ["100.64.0.4"] }
  ]

  readonly property bool tsOn: demo || (!!tailscale && tailscale.active)
  readonly property bool tsLogin: !!tailscale && tailscale.needsLogin
  readonly property bool lcRunning: !!tailscaleconnect && tailscaleconnect.running
  readonly property bool lcSession: !!tailscaleconnect && tailscaleconnect.sessions > 0
  readonly property var pendingList: tailscaleconnect ? tailscaleconnect.pending : []
  readonly property var connectedList: tailscaleconnect ? tailscaleconnect.connected : []

  readonly property var machines: {
    var list = demo ? demoMachines.slice(0) : (tailscale ? tailscale.peers.slice(0) : [])
    list.sort(function(a, b) {
      if ((a.Online === true) !== (b.Online === true)) return a.Online === true ? -1 : 1
      return String(a.DisplayName || "").localeCompare(String(b.DisplayName || ""))
    })
    return list
  }
  readonly property int onlineCount: {
    var n = 0
    for (var i = 0; i < machines.length; i++) if (machines[i].Online === true) n++
    return n
  }

  // Page affichée sous l'en-tête : "" (accueil), "appareils" ou "historique".
  property string page: ""
  property string armedDevice: ""       // appareil dont on demande confirmation (ajout ou retrait)
  onPageChanged: { armedDevice = ""; if (page !== "") pageFlick.contentY = 0; if (tailscaleconnect && page === "appareils") tailscaleconnect.refreshDevices(); if (tailscaleconnect && page === "historique") tailscaleconnect.refreshEvents() }
  readonly property var demoDevices: [
    { nom: "pixel-demo", os: "android", ip: "100.64.0.3", en_ligne: true, connu: true, autorise: true, controle: true, sans_demander: true },
    { nom: strings.t("demo.tablet"), os: "iOS", ip: "100.64.0.6", en_ligne: false, connu: true, autorise: true, controle: false },
    { nom: strings.t("demo.desktop"), os: "windows", ip: "100.64.0.5", en_ligne: true, connu: true, autorise: false, controle: false },
    { nom: "nas", os: "linux", ip: "100.64.0.2", en_ligne: true, connu: true, autorise: false, controle: false }
  ]
  readonly property var demoEvents: [
    { quand: "2026-01-15T21:04", genre: "session", appareil: "pixel-demo", texte: strings.t("demo.connected"), en_cours: false, duree_s: 2520 },
    { quand: "2026-01-15T20:58", genre: "refus", appareil: "nas", texte: strings.t("demo.refused"), en_cours: false, duree_s: -1 },
    { quand: "2026-01-15T18:30", genre: "liste", appareil: strings.t("demo.tablet"), texte: strings.t("demo.allowed"), en_cours: false, duree_s: -1 },
    { quand: "2026-01-14T09:12", genre: "session", appareil: "pixel-demo", texte: strings.t("demo.connected"), en_cours: false, duree_s: 900 }
  ]
  readonly property var deviceList: demo ? demoDevices : (tailscaleconnect ? tailscaleconnect.allDevices : [])
  readonly property var eventList: demo ? demoEvents : (tailscaleconnect ? tailscaleconnect.events : [])
  function canControl(name) {
    var d = tailscaleconnect ? tailscaleconnect.devices : []
    for (var i = 0; i < d.length; i++) if (d[i].nom.toLowerCase() === String(name).toLowerCase()) return d[i].controle
    return false
  }
  function minutesText(m) { return m % 60 === 0 ? (m / 60) + " h" : m > 60 ? Math.floor(m / 60) + " h " + (m % 60) : m + " min" }
  function connectedText(v) {
    var t = strings.t(v.regarder || !canControl(v.nom) ? "session.watching" : "session.controlling").arg(v.nom)
    return v.limite ? t + "  ·  " + strings.t("session.minutesLeft").arg(Math.max(1, Math.ceil(v.reste_s / 60))) : t
  }
  function eventText(e) {
    if (e.en_cours) return strings.t("history.now").arg(e.texte)
    if (e.duree_s < 0) return e.texte + (e.fois > 1 ? "  ·  " + strings.tn("history.times", e.fois).arg(e.fois) : "")
    return e.texte + " " + (e.duree_s < 60 ? e.duree_s + " s" : minutesText(Math.round(e.duree_s / 60)))
  }
  function eventDate(q) {
    var jour = new Date(parseInt(q.slice(0, 4), 10), parseInt(q.slice(5, 7), 10) - 1, parseInt(q.slice(8, 10), 10))
    var d = Qt.locale(strings.t("locale")).toString(jour, strings.t("date.dayMonth"))
    return (q.slice(0, 10) === Qt.formatDate(new Date(), "yyyy-MM-dd") ? "" : d + "  ") + q.slice(11, 16)
  }
  property string copiedKey: ""
  // « Mes appareils » (comme le panneau de TailRemote) : ordinateurs où TailscaleConnect tourne → Connecter.
  readonly property var demoComputers: [
    { nom: strings.t("demo.desktop"), os: "windows", ip: "100.64.0.5", url: "https://bureau.exemple.ts.net:7443", actif: true },
    { nom: "nas", os: "linux", ip: "100.64.0.2", url: "", actif: false }
  ]
  readonly property var computerList: demo ? demoComputers : (tailscaleconnect ? tailscaleconnect.computers : [])
  function connectUrlFor(ip) {
    for (var i = 0; i < computerList.length; i++)
      if (computerList[i].ip === ip && computerList[i].actif && computerList[i].url !== "") return computerList[i].url
    return ""
  }
  readonly property int connectableCount: {
    var n = 0
    for (var i = 0; i < computerList.length; i++) if (computerList[i].actif && computerList[i].url !== "") n++
    return n
  }
  property bool showQr: false
  readonly property string linkUrl: tailscaleconnect ? tailscaleconnect.linkUrl : ""
  // Pendant une session, la carte laisse la place à « Tout couper » : le partage revient après.
  readonly property bool linkReady: page === "" && tsOn && linkUrl !== "" && !!tailscaleconnect && tailscaleconnect.installed && !lcSession
  Binding {
    when: !!root.tailscaleconnect
    target: root.tailscaleconnect
    property: "demoUrl"
    value: root.demo ? "https://atelier.exemple.ts.net:7443" : ""
  }
  Timer { id: copiedTimer; interval: 1400; onTriggered: root.copiedKey = "" }

  function close() { if (owner && "close" in owner) owner.close(); else root.open = false }
  function ipOf(peer) { return peer && peer.TailscaleIPs && peer.TailscaleIPs.length > 0 ? String(peer.TailscaleIPs[0]) : "" }
  function copyIp(peer, key) {
    if (!tailscale || !peer) return
    tailscale.copyPeerIp(peer)
    root.copiedKey = key
    copiedTimer.restart()
  }

  function tsTitle() {
    if (demo) return "atelier"
    if (!tailscale || !tailscale.installed) return "Tailscale"
    return tailscale.selfName || "Tailscale"
  }
  function tsSubtitle() {
    if (demo) return strings.t("tailnet.connected") + "  ·  100.64.0.1"
    if (!tailscale || !tailscale.installed) return strings.t("tailnet.notInstalled")
    if (tsLogin) return strings.t("tailnet.loginNeeded")
    if (tsOn) return strings.t("tailnet.connected") + (tailscale.selfIp ? "  ·  " + tailscale.selfIp : "")
    return strings.t("tailnet.disconnected")
  }
  function lcSubtitle() {
    if (!tailscaleconnect || !tailscaleconnect.installed) return strings.t("remote.notInstalled")
    if (!lcRunning) return strings.t("remote.off")
    if (lcSession) return strings.tn("remote.sessions", tailscaleconnect.sessions).arg(tailscaleconnect.sessions)
    var n = tailscaleconnect.devices.length
    return n === 0 ? strings.t("remote.readyNone") : strings.tn("remote.ready", n).arg(n)
  }

  onOpenChanged: {
    if (bar) {
      if (open) bar.requestPopout(owner || root)
      else if (bar.activePopout === (owner || root)) bar.releasePopout(owner || root)
    }
    if (open) {
      if (tailscale) tailscale.refresh(false, true)
      if (tailscaleconnect) { tailscaleconnect.refresh(); tailscaleconnect.refreshLink(); tailscaleconnect.refreshComputers() }
    } else {
      showQr = false
      page = ""
    }
  }

  implicitWidth: 384
  implicitHeight: content.implicitHeight + 36
  color: "transparent"
  visible: open || card.opacity > 0
  mask: Region { item: root.open ? card : null }

  HyprlandFocusGrab {
    active: root.open
    windows: root.anchorWindow ? [root, root.anchorWindow] : [root]
    onCleared: root.close()
  }

  anchor {
    id: popupAnchor
    window: root.anchorWindow
    adjustment: PopupAdjustment.Slide
    edges: Edges.Top | Edges.Left
    gravity: Edges.Bottom | Edges.Right
    rect.width: 1
    rect.height: 1
    onAnchoring: {
      if (!root.anchorItem || !root.bar) return
      var target = root.anchorItem
      var w = root.implicitWidth, h = root.implicitHeight
      var localX = target.width / 2 - w / 2
      var localY = target.height + root.margin + 4
      if (root.bar.position === "bottom") localY = -h - root.margin - 4
      var window = target.QsWindow.window
      if (!window) return
      var point = window.contentItem.mapFromItem(target, localX, localY)
      point.x = Math.max(root.margin, Math.min(point.x, window.width - w - root.margin))
      popupAnchor.rect.x = Math.round(point.x)
      popupAnchor.rect.y = Math.round(point.y)
    }
  }

  // Texte en clair, toujours en PlainText.
  component Label: Text {
    textFormat: Text.PlainText
    font.family: root.sans
    color: Qt.rgba(1, 1, 1, 0.92)
    elide: Text.ElideRight
  }

  component SectionTitle: Label {
    font.pixelSize: 11
    font.weight: Font.DemiBold
    font.letterSpacing: 1.6
    color: Qt.rgba(1, 1, 1, 0.45)
  }

  // Sous-carte de verre : voile clair, liseré, reflet en haut ; `accent` teinte le liseré.
  component GlassCard: Rectangle {
    property color accent: "transparent"
    radius: 20
    color: Qt.rgba(1, 1, 1, 0.05)
    border.width: 1
    border.color: accent.a > 0 ? Qt.rgba(accent.r, accent.g, accent.b, 0.38) : Qt.rgba(1, 1, 1, 0.09)
    Behavior on border.color { ColorAnimation { duration: Style.duration(300) } }
    Rectangle {
      anchors.fill: parent
      radius: parent.radius
      gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.06) }
        GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.0) }
      }
    }
  }

  // Pastille ronde d'icône (badge) ; `accent` la teinte.
  component Badge: Rectangle {
    property color accent: "transparent"
    width: 48; height: 48; radius: 24
    color: accent.a > 0 ? Qt.rgba(accent.r, accent.g, accent.b, 0.16) : Qt.rgba(1, 1, 1, 0.07)
    border.width: 1
    border.color: accent.a > 0 ? Qt.rgba(accent.r, accent.g, accent.b, 0.45) : Qt.rgba(1, 1, 1, 0.12)
    Behavior on color { ColorAnimation { duration: Style.duration(300) } }
  }

  Item {
    id: card
    anchors.fill: parent
    property real shown: root.open ? 1 : 0
    Behavior on shown {
      id: showing
      NumberAnimation {
        duration: Style.duration(showing.targetValue > 0 ? 200 : 120)
        easing.type: Easing.OutQuint
      }
    }
    opacity: shown
    scale: 0.97 + 0.03 * shown
    transformOrigin: Item.Top

    Keys.onEscapePressed: root.close()

    // fond du verre, opaque (hors ClippingRectangle, dont le shader réduit l'alpha)
    Rectangle {
      anchors.fill: parent
      radius: 26
      color: Qt.rgba(0.075, 0.075, 0.083, 1.0)
    }

    ClippingRectangle {
      anchors.fill: parent
      radius: 26
      color: "transparent"

      // halos dans la carte seulement (jamais de flou plein écran) : blanc en haut à gauche,
      // vert en bas à droite quand le tailnet est actif, rouge pendant une session TailscaleConnect.
      Item {
        id: blooms
        anchors.fill: parent
        visible: false
        Rectangle { x: -90; y: -110; width: 300; height: 260; radius: 150; color: Qt.rgba(1, 1, 1, 0.20) }
        Rectangle {
          x: parent.width - 210; y: parent.height - 230; width: 300; height: 260; radius: 150
          color: root.lcSession ? Qt.rgba(0.9, 0.28, 0.3, 0.34)
               : root.tsOn ? Qt.rgba(0.36, 0.81, 0.6, 0.26) : Qt.rgba(1, 1, 1, 0.07)
          Behavior on color { ColorAnimation { duration: Style.duration(500) } }
        }
      }
      MultiEffect {
        anchors.fill: blooms
        source: blooms
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        opacity: 0.6
      }
      Rectangle {
        anchors.fill: parent
        gradient: Gradient {
          GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.08) }
          GradientStop { position: 0.3; color: Qt.rgba(1, 1, 1, 0.015) }
          GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.28) }
        }
      }

      Column {
        id: content
        x: 18
        y: 18
        width: parent.width - 36
        spacing: 14

        // ------------------------------------------------------------- en-tête
        Item {
          width: parent.width
          height: 28
          Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Rectangle {
              width: 8; height: 8; radius: 4
              anchors.verticalCenter: parent.verticalCenter
              color: root.lcSession ? root.redColor : root.tsOn ? root.onColor : Qt.rgba(1, 1, 1, 0.3)
              Behavior on color { ColorAnimation { duration: Style.duration(300) } }
            }
            SectionTitle {
              anchors.verticalCenter: parent.verticalCenter
              text: "TAILSCALE"
              font.letterSpacing: 2.2
              color: Qt.rgba(1, 1, 1, 0.55)
            }
          }
          Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            GlassButton {
              h: 28
              iconSize: 15
              icon: Icons.refresh
              spinning: !!root.tailscale && root.tailscale.refreshing && root.open
              onClicked: {
                if (root.tailscale) root.tailscale.refresh(false, true)
                if (root.tailscaleconnect) { root.tailscaleconnect.refresh(); root.tailscaleconnect.refreshComputers() }
              }
            }
            GlassButton {
              h: 28
              iconSize: 15
              icon: Icons.options
              onClicked: root.advancedRequested()
            }
          }
        }

        // ------------------------------------------------------------- tailnet
        GlassCard {
          width: parent.width
          height: 84
          accent: root.tsOn ? root.onColor : "transparent"

          Badge {
            id: tsBadge
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            accent: root.tsOn ? root.onColor : "transparent"
            TailscaleIcon {
              anchors.centerIn: parent
              iconSize: 20
              color: root.tsOn ? root.onColor : Qt.rgba(1, 1, 1, 0.75)
              badgeColor: root.redColor
              crossed: !root.tsOn && !root.tsLogin
              warning: root.tsLogin
            }
          }

          Column {
            anchors.left: tsBadge.right
            anchors.leftMargin: 14
            anchors.right: tsSwitch.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Label {
              width: parent.width
              text: root.tsTitle()
              font.pixelSize: 16
              font.weight: Font.DemiBold
              color: "white"
            }
            Label {
              width: parent.width
              text: root.tsSubtitle()
              font.pixelSize: 12
              font.features: ({ "tnum": 1 })
              color: Qt.rgba(1, 1, 1, 0.62)
            }
          }

          GlassSwitch {
            id: tsSwitch
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: !!root.tailscale && root.tailscale.installed
            checked: root.tsOn
            busy: !!root.tailscale && root.tailscale.busy
            onToggled: if (root.tailscale) root.tailscale.toggleTailscale()
          }
        }

        Label {
          visible: !!root.tailscale && (root.tailscale.actionStatus !== "" || root.tailscale.lastError !== "")
          width: parent.width
          text: root.tailscale ? (root.tailscale.actionStatus !== "" ? root.tailscale.actionStatus : root.tailscale.lastError) : ""
          font.pixelSize: 12
          color: root.tailscale && root.tailscale.lastError !== "" && root.tailscale.actionStatus === "" ? "#f3a3a3" : Qt.rgba(1, 1, 1, 0.6)
          wrapMode: Text.Wrap
          maximumLineCount: 3
        }

        // ------------------------------------------------------------- TailscaleConnect
        GlassCard {
          width: parent.width
          height: lcColumn.implicitHeight + 32
          accent: root.lcSession ? root.redColor : root.pendingList.length > 0 ? "#f0b45a" : "transparent"

          Column {
            id: lcColumn
            x: 16
            y: 16
            width: parent.width - 32
            spacing: 12

            Item {
              width: parent.width
              height: 48

              Badge {
                id: lcBadge
                anchors.verticalCenter: parent.verticalCenter
                accent: root.lcSession ? root.redColor : root.lcRunning ? Qt.rgba(1, 1, 1, 0.9) : "transparent"
                Label {
                  anchors.centerIn: parent
                  text: root.lcSession ? Icons.monitorShare : Icons.monitor
                  font.family: Icons.font
                  font.pixelSize: 22
                  elide: Text.ElideNone
                  color: root.lcSession ? "#ff8a8d" : root.lcRunning ? "white" : Qt.rgba(1, 1, 1, 0.55)
                  SequentialAnimation on opacity {
                    running: root.lcSession && root.open
                    loops: Animation.Infinite
                    alwaysRunToEnd: true
                    NumberAnimation { to: 0.45; duration: 900; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 1.0; duration: 900; easing.type: Easing.InOutSine }
                  }
                }
              }

              Column {
                anchors.left: lcBadge.right
                anchors.leftMargin: 14
                anchors.right: lcSwitch.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Label {
                  width: parent.width
                  text: strings.t("remote.title")
                  font.pixelSize: 16
                  font.weight: Font.DemiBold
                  color: "white"
                }
                Label {
                  width: parent.width
                  text: root.lcSubtitle()
                  font.pixelSize: 12
                  color: root.lcSession ? "#ff9a9c" : Qt.rgba(1, 1, 1, 0.62)
                }
              }

              GlassSwitch {
                id: lcSwitch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: !!root.tailscaleconnect && root.tailscaleconnect.installed
                checked: root.lcRunning
                busy: !!root.tailscaleconnect && root.tailscaleconnect.busy
                accent: root.lcSession ? root.redColor : root.onColor
                onToggled: if (root.tailscaleconnect) { root.lcRunning ? root.tailscaleconnect.stop() : root.tailscaleconnect.start() }
              }
            }

            // Demandes d'accès en attente.
            Repeater {
              model: root.pendingList
              delegate: Rectangle {
                id: ask
                required property var modelData
                readonly property bool control: root.canControl(modelData.nom)
                property int minutes: 0
                width: lcColumn.width
                height: 124
                radius: 15
                color: Qt.rgba(0.94, 0.71, 0.35, 0.08)
                border.width: 1
                border.color: Qt.rgba(0.94, 0.71, 0.35, 0.35)

                Label {
                  x: 14; y: 12
                  width: parent.width - 28
                  text: Icons.shieldLock + "  " + modelData.nom
                  font.pixelSize: 13
                  font.weight: Font.DemiBold
                  color: "#f6cf8f"
                }
                Label {
                  x: 14; y: 30
                  width: parent.width - 28
                  text: strings.t(ask.control ? "ask.control" : "ask.watch").arg(modelData.ip)
                  font.pixelSize: 11
                  color: Qt.rgba(1, 1, 1, 0.5)
                }
                // Pour combien de temps : un accès qui s'arrête tout seul, cette fois (sans limite), ou toujours (ne plus demander).
                Row {
                  x: 10; y: 50
                  spacing: 6
                  Repeater {
                    model: [15, 60, 0, -1]
                    delegate: GlassButton {
                      required property int modelData
                      h: 26; fontSize: 11
                      width: (ask.width - 38) / 4
                      solid: ask.minutes === modelData
                      label: modelData < 0 ? strings.t("ask.always") : modelData === 0 ? strings.t("ask.thisTime") : root.minutesText(modelData)
                      onClicked: ask.minutes = modelData
                    }
                  }
                }
                Row {
                  anchors.right: parent.right
                  anchors.rightMargin: 10
                  anchors.bottom: parent.bottom
                  anchors.bottomMargin: 10
                  spacing: 6
                  id: answers
                  readonly property real part: ask.control ? (ask.width - 32) / 3 : (ask.width - 26) / 2
                  GlassButton {
                    width: answers.part
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.close
                    label: strings.t("action.refuse")
                    enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy
                    onClicked: root.tailscaleconnect.refuse(modelData.nom)
                  }
                  GlassButton {
                    visible: ask.control
                    width: answers.part
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.eye
                    label: strings.t("action.watch")
                    enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy && ask.minutes >= 0
                    onClicked: root.tailscaleconnect.accept(modelData.nom, ask.minutes, true)
                  }
                  GlassButton {
                    width: answers.part
                    h: 30; fontSize: 12; iconSize: 14
                    solid: true
                    icon: Icons.check
                    label: strings.t("action.accept")
                    enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy
                    onClicked: root.tailscaleconnect.accept(modelData.nom, ask.minutes, false)
                  }
                }
              }
            }

            // Appareils connectés.
            Repeater {
              model: root.connectedList
              delegate: Row {
                required property var modelData
                width: lcColumn.width
                spacing: 9
                Rectangle {
                  width: 8; height: 8; radius: 4
                  anchors.verticalCenter: parent.verticalCenter
                  color: root.redColor
                }
                Label {
                  width: parent.width - 17
                  anchors.verticalCenter: parent.verticalCenter
                  text: root.connectedText(modelData)
                  font.pixelSize: 12
                  color: "#ffb3b5"
                }
              }
            }

            GlassButton {
              visible: root.lcRunning && root.lcSession
              width: lcColumn.width
              h: 40
              fontSize: 13
              iconSize: 16
              tint: root.redColor
              icon: Icons.cutAll
              label: strings.t("action.disconnectAll")
              enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy
              onClicked: root.tailscaleconnect.cutAll()
            }

            // Partager : lien de connexion + QR code, pour tous les appareils autorisés du tailnet.
            Rectangle {
              id: shareRow
              visible: root.linkReady
              width: lcColumn.width
              height: 44
              radius: 15
              color: Qt.rgba(1, 1, 1, 0.045)
              border.width: 1
              border.color: root.copiedKey === "lien" ? Qt.rgba(0.36, 0.81, 0.6, 0.5) : Qt.rgba(1, 1, 1, 0.08)
              Behavior on border.color { ColorAnimation { duration: Style.duration(160) } }

              Label {
                id: linkGlyph
                x: 13
                anchors.verticalCenter: parent.verticalCenter
                text: Icons.link
                font.family: Icons.font
                font.pixelSize: 16
                elide: Text.ElideNone
                color: root.lcRunning ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(1, 1, 1, 0.45)
              }
              Column {
                anchors.left: linkGlyph.right
                anchors.leftMargin: 10
                anchors.right: shareActions.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Label {
                  width: parent.width
                  text: root.copiedKey === "lien" ? strings.t("link.copied") : strings.t("link.title")
                  font.pixelSize: 11
                  color: root.copiedKey === "lien" ? root.onColor : Qt.rgba(1, 1, 1, 0.5)
                }
                Label {
                  width: parent.width
                  text: root.linkUrl.replace(/^https:\/\//, "")
                  font.pixelSize: 12
                  font.weight: Font.Medium
                  font.features: ({ "tnum": 1 })
                  elide: Text.ElideMiddle
                  color: root.lcRunning ? "white" : Qt.rgba(1, 1, 1, 0.55)
                }
              }
              Row {
                id: shareActions
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                GlassButton {
                  h: 28; iconSize: 15
                  icon: Icons.qrcode
                  solid: root.showQr
                  onClicked: root.showQr = !root.showQr
                }
                GlassButton {
                  h: 28; iconSize: 14
                  icon: Icons.copy
                  onClicked: {
                    root.tailscaleconnect.copyLink()
                    root.copiedKey = "lien"
                    copiedTimer.restart()
                  }
                }
              }
            }

            Item {
              visible: root.linkReady && root.showQr
              width: lcColumn.width
              height: visible ? qrPlate.height : 0

              // QR sur fond blanc, marge de 4 modules au moins (exigée par les lecteurs).
              Rectangle {
                id: qrPlate
                anchors.horizontalCenter: parent.horizontalCenter
                width: 196; height: 196
                radius: 18
                color: "white"
                opacity: root.lcRunning ? 1 : 0.55
                Canvas {
                  id: qrCanvas
                  anchors.centerIn: parent
                  width: 152; height: 152
                  renderStrategy: Canvas.Cooperative
                  onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.fillStyle = "white"
                    ctx.fillRect(0, 0, width, height)
                    var svc = root.tailscaleconnect
                    var n = svc ? svc.qrSize : 0
                    var mods = svc ? svc.qrModules : ""
                    if (n <= 0 || mods.length !== n * n) return
                    var m = Math.max(1, Math.floor(Math.min(width, height) / n))
                    var off = Math.floor((width - m * n) / 2)
                    ctx.fillStyle = "#111114"
                    for (var y = 0; y < n; y++)
                      for (var x = 0; x < n; x++)
                        if (mods.charCodeAt(y * n + x) === 49) ctx.fillRect(off + x * m, off + y * m, m, m)
                  }
                  Connections {
                    target: root.tailscaleconnect
                    function onQrModulesChanged() { qrCanvas.requestPaint() }
                  }
                  onVisibleChanged: if (visible) requestPaint()
                }
              }
            }

            Label {
              visible: root.linkReady
              width: lcColumn.width
              text: root.lcRunning
                  ? strings.t("link.help")
                  : strings.t("link.helpOff")
              font.pixelSize: 11
              color: Qt.rgba(1, 1, 1, 0.5)
              wrapMode: Text.Wrap
              elide: Text.ElideNone
            }

            // Lancer au démarrage (désactivé par défaut) ; masqué pendant une session.
            Item {
              visible: root.page === "" && !!root.tailscaleconnect && root.tailscaleconnect.installed && !root.lcSession
              width: lcColumn.width
              height: 24
              Label {
                anchors.left: parent.left
                anchors.right: autostartSwitch.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: strings.t("remote.autostart")
                font.pixelSize: 12
                color: Qt.rgba(1, 1, 1, 0.75)
              }
              GlassSwitch {
                id: autostartSwitch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 38
                height: 22
                checked: !!root.tailscaleconnect && root.tailscaleconnect.autostart
                enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy
                onToggled: root.tailscaleconnect.setAutostart(!root.tailscaleconnect.autostart)
              }
            }

            // Les deux pages de la carte.
            Row {
              visible: root.demo || (!!root.tailscaleconnect && root.tailscaleconnect.installed)
              width: lcColumn.width
              spacing: 8
              Repeater {
                model: [{ page: "appareils", label: strings.t("devices.tab"), icon: Icons.devices }, { page: "historique", label: strings.t("history.tab"), icon: Icons.history }]
                delegate: GlassButton {
                  required property var modelData
                  width: (lcColumn.width - 8) / 2
                  h: 34; fontSize: 12; iconSize: 15
                  icon: modelData.icon
                  label: modelData.label
                  solid: root.page === modelData.page
                  onClicked: root.page = root.page === modelData.page ? "" : modelData.page
                }
              }
            }

            Label {
              visible: !!root.tailscaleconnect && root.tailscaleconnect.lastError !== ""
              width: lcColumn.width
              text: root.tailscaleconnect ? root.tailscaleconnect.lastError : ""
              font.pixelSize: 11
              color: "#f3a3a3"
              wrapMode: Text.Wrap
              maximumLineCount: 3
            }
          }
        }

        // ------------------------------------------------- page : appareils ou historique
        SectionTitle {
          visible: root.page !== ""
          text: root.page === "appareils" ? strings.t("devices.title") : strings.t("history.title")
        }
        Flickable {
          id: pageFlick
          visible: root.page !== ""
          width: parent.width
          height: Math.min(pageColumn.implicitHeight, 6 * 52 - 8)
          contentHeight: pageColumn.implicitHeight
          clip: true
          boundsBehavior: Flickable.StopAtBounds
          interactive: contentHeight > height

          Column {
            id: pageColumn
            width: pageFlick.width
            spacing: 8

            Label {
              visible: root.page === "appareils" ? root.deviceList.length === 0 : root.eventList.length === 0
              width: parent.width
              text: root.page === "appareils" ? strings.t("devices.none") : strings.t("history.none")
              font.pixelSize: 12
              color: Qt.rgba(1, 1, 1, 0.5)
            }

            Repeater {
              model: root.page === "appareils" ? root.deviceList : []
              delegate: Rectangle {
                id: dev
                required property var modelData
                readonly property bool armed: root.armedDevice === modelData.nom
                width: pageColumn.width
                readonly property bool canTrust: modelData.autorise && !/^lan-/i.test(modelData.nom)
                height: armed ? (canTrust ? 120 : 84) : 44
                radius: 15
                color: Qt.rgba(1, 1, 1, armed ? 0.08 : 0.045)
                border.width: 1
                border.color: modelData.autorise ? Qt.rgba(0.36, 0.81, 0.6, 0.35) : Qt.rgba(1, 1, 1, 0.08)

                Label {
                  id: devGlyph
                  x: 13
                  y: (44 - height) / 2
                  text: Icons.osIcon(dev.modelData.os)
                  font.family: Icons.font
                  font.pixelSize: 17
                  elide: Text.ElideNone
                  color: Qt.rgba(1, 1, 1, dev.modelData.en_ligne ? 0.85 : 0.4)
                }
                Column {
                  anchors.left: devGlyph.right
                  anchors.leftMargin: 11
                  anchors.right: devActions.left
                  anchors.rightMargin: 8
                  y: (44 - height) / 2
                  spacing: 1
                  Label { width: parent.width; text: dev.modelData.nom; font.pixelSize: 13; font.weight: Font.Medium }
                  Label {
                    width: parent.width
                    text: dev.modelData.autorise ? strings.t(dev.modelData.controle ? "devices.controls" : "devices.watches") + (dev.modelData.sans_demander ? "  ·  " + strings.t("devices.withoutAsking") : "")
                                                   + (dev.modelData.connu ? "" : "  ·  " + strings.t("devices.gone"))
                                                 : dev.modelData.ip + (dev.modelData.en_ligne ? "" : "  ·  " + strings.t("devices.offline"))
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                    color: dev.modelData.autorise ? root.onColor : Qt.rgba(1, 1, 1, 0.5)
                  }
                }
                Row {
                  id: devActions
                  anchors.right: parent.right
                  anchors.rightMargin: 8
                  y: 8
                  GlassButton {
                    h: 28; fontSize: 12; iconSize: 14
                    label: dev.armed ? strings.t("action.cancel") : dev.modelData.autorise ? strings.t("action.change") : strings.t("action.allow")
                    enabled: !!root.tailscaleconnect && !root.tailscaleconnect.busy
                    onClicked: root.armedDevice = dev.armed ? "" : dev.modelData.nom
                  }
                }
                // Le choix des droits sert de confirmation : rien ne change au premier clic.
                Row {
                  visible: dev.armed
                  x: 8; y: 46
                  spacing: 6
                  readonly property real part: (dev.width - 16 - spacing * (dev.modelData.autorise ? 2 : 1)) / (dev.modelData.autorise ? 3 : 2)
                  id: devChoice
                  GlassButton {
                    width: devChoice.part
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.cursor
                    label: strings.t("action.control")
                    solid: dev.modelData.autorise && dev.modelData.controle
                    onClicked: { root.armedDevice = ""; root.tailscaleconnect.allow(dev.modelData.nom, false) }
                  }
                  GlassButton {
                    width: devChoice.part
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.eye
                    label: strings.t("action.watch")
                    solid: dev.modelData.autorise && !dev.modelData.controle
                    onClicked: { root.armedDevice = ""; root.tailscaleconnect.allow(dev.modelData.nom, true) }
                  }
                  GlassButton {
                    visible: dev.modelData.autorise
                    width: devChoice.part
                    h: 30; fontSize: 12; iconSize: 14
                    tint: root.redColor
                    icon: Icons.close
                    label: strings.t("action.remove")
                    onClicked: { root.armedDevice = ""; root.tailscaleconnect.remove(dev.modelData.nom) }
                  }
                }
                // Faut-il l'accepter sur ce PC quand il se connecte ?
                Row {
                  visible: dev.armed && dev.canTrust
                  x: 8; y: 82
                  spacing: 6
                  GlassButton {
                    width: (dev.width - 22) / 2
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.shieldLock
                    label: strings.t("action.askMe")
                    solid: !dev.modelData.sans_demander
                    onClicked: { root.armedDevice = ""; root.tailscaleconnect.trust(dev.modelData.nom, false) }
                  }
                  GlassButton {
                    width: (dev.width - 22) / 2
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.check
                    label: strings.t("action.alwaysAccept")
                    solid: dev.modelData.sans_demander === true
                    onClicked: { root.armedDevice = ""; root.tailscaleconnect.trust(dev.modelData.nom, true) }
                  }
                }
              }
            }

            Repeater {
              model: root.page === "historique" ? root.eventList : []
              delegate: Item {
                id: ev
                required property var modelData
                width: pageColumn.width
                height: 34
                Rectangle {
                  id: evDot
                  x: 4
                  width: 8; height: 8; radius: 4
                  anchors.verticalCenter: parent.verticalCenter
                  color: ev.modelData.genre === "session" ? root.onColor : ev.modelData.genre === "refus" ? "#f0b45a"
                       : ev.modelData.genre === "alerte" ? root.redColor : Qt.rgba(1, 1, 1, 0.35)
                }
                Column {
                  anchors.left: evDot.right
                  anchors.leftMargin: 12
                  anchors.right: evDate.left
                  anchors.rightMargin: 8
                  anchors.verticalCenter: parent.verticalCenter
                  spacing: 1
                  Label { width: parent.width; text: ev.modelData.appareil; font.pixelSize: 13; font.weight: Font.Medium }
                  Label { width: parent.width; text: root.eventText(ev.modelData); font.pixelSize: 11; color: Qt.rgba(1, 1, 1, 0.55) }
                }
                Label {
                  id: evDate
                  anchors.right: parent.right
                  anchors.rightMargin: 4
                  anchors.verticalCenter: parent.verticalCenter
                  text: root.eventDate(ev.modelData.quand)
                  font.pixelSize: 11
                  font.features: ({ "tnum": 1 })
                  color: Qt.rgba(1, 1, 1, 0.45)
                }
              }
            }
          }
        }

        // ------------------------------------------------------------- machines
        SectionTitle {
          visible: root.page === "" && root.machines.length > 0
          text: strings.t("machines.title").arg(root.onlineCount).arg(root.machines.length)
                + (root.connectableCount > 0 ? "  ·  " + strings.t("machines.connectable").arg(root.connectableCount) : "")
        }

        Flickable {
          id: machineFlick
          visible: root.page === "" && root.machines.length > 0
          width: parent.width
          height: Math.min(machineColumn.implicitHeight, 5 * 52 - 8)
          contentHeight: machineColumn.implicitHeight
          clip: true
          boundsBehavior: Flickable.StopAtBounds
          interactive: contentHeight > height

          Column {
            id: machineColumn
            width: machineFlick.width
            spacing: 8

            Repeater {
              model: root.machines
              delegate: Rectangle {
                id: tile
                required property var modelData
                required property int index
                readonly property bool online: modelData.Online === true
                readonly property string ip: root.ipOf(modelData)
                readonly property string key: "m" + index + ":" + ip
                readonly property string connectUrl: online ? root.connectUrlFor(ip) : ""
                width: machineColumn.width
                // Ordinateur où TailscaleConnect tourne : une deuxième ligne, « Regarder » et « Connecter ».
                readonly property int line: 44
                height: connectUrl !== "" ? line + 38 : line
                radius: 15
                color: tileArea.pressed ? Qt.rgba(1, 1, 1, 0.12)
                     : tileArea.containsMouse ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(1, 1, 1, 0.045)
                border.width: 1
                border.color: root.copiedKey === key ? Qt.rgba(0.36, 0.81, 0.6, 0.5) : Qt.rgba(1, 1, 1, 0.08)
                opacity: online ? 1 : 0.45
                Behavior on color { ColorAnimation { duration: Style.duration(120) } }

                MouseArea {
                  id: tileArea
                  anchors.fill: parent
                  hoverEnabled: true
                  cursorShape: tile.ip !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                  onClicked: if (tile.ip !== "") root.copyIp(tile.modelData, tile.key)
                }

                Label {
                  id: osGlyph
                  x: 13
                  y: (tile.line - height) / 2
                  text: Icons.osIcon(tile.modelData.OS)
                  font.family: Icons.font
                  font.pixelSize: 17
                  elide: Text.ElideNone
                  color: tile.online ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(1, 1, 1, 0.5)
                }

                Column {
                  anchors.left: osGlyph.right
                  anchors.leftMargin: 11
                  anchors.right: actions.left
                  anchors.rightMargin: 8
                  y: (tile.line - height) / 2
                  spacing: 1
                  Label {
                    width: parent.width
                    text: String(tile.modelData.DisplayName || tile.modelData.HostName || "?")
                    font.pixelSize: 13
                    font.weight: Font.Medium
                  }
                  Label {
                    width: parent.width
                    text: root.copiedKey === tile.key ? strings.t("machines.addressCopied")
                        : (tile.ip !== "" ? tile.ip : "") + (tile.online ? "" : "  ·  " + strings.t("devices.offline"))
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                    color: root.copiedKey === tile.key ? root.onColor : Qt.rgba(1, 1, 1, 0.5)
                  }
                }

                Row {
                  id: actions
                  anchors.right: parent.right
                  anchors.rightMargin: 8
                  y: (tile.line - height) / 2
                  spacing: 4
                  GlassButton {
                    visible: !!root.tailscale && root.tailscale.canSendFiles(tile.modelData)
                    h: 28; iconSize: 14
                    icon: Icons.send
                    onClicked: root.tailscale.sendFile(tile.modelData)
                  }
                  GlassButton {
                    h: 28; iconSize: 14
                    icon: Icons.copy
                    enabled: tile.ip !== ""
                    onClicked: root.copyIp(tile.modelData, tile.key)
                  }
                }

                Row {
                  id: remote
                  visible: tile.connectUrl !== ""
                  x: 8
                  y: tile.line
                  spacing: 6
                  readonly property real half: (tile.width - 16 - spacing) / 2
                  GlassButton {
                    width: remote.half
                    h: 30; fontSize: 12; iconSize: 14
                    icon: Icons.eye
                    label: strings.t("action.watch")
                    onClicked: {
                      if (root.tailscaleconnect) root.tailscaleconnect.watch(tile.connectUrl)
                      root.close()
                    }
                  }
                  GlassButton {
                    width: remote.half
                    h: 30; fontSize: 12; iconSize: 14
                    solid: true
                    icon: Icons.openNew
                    label: strings.t("action.connect")
                    onClicked: {
                      if (root.tailscaleconnect) root.tailscaleconnect.connectTo(tile.connectUrl)
                      root.close()
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
}
