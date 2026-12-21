import QtQuick
import qs.Commons

import "Icons.js" as Icons

// Bouton pilule en verre neutre (même dessin que piwi.nordvpn-glass) : transparent au repos,
// voile clair au survol ; `solid` = pilule blanche pleine (action principale) ; `tint` = teinte
// (rouge pour « Tout couper »).
Item {
  id: b

  property string icon: ""
  property string label: ""
  property bool solid: false
  property color tint: "transparent"
  readonly property bool tinted: tint.a > 0
  property bool spinning: false
  property real h: 36
  property int iconSize: 16
  property int fontSize: 13
  readonly property string sans: "Adwaita Sans"

  signal clicked()

  onSpinningChanged: if (!spinning) glyph.rotation = 0

  implicitHeight: h
  implicitWidth: label === "" ? h : row.implicitWidth + 30
  opacity: enabled ? 1 : 0.4

  Rectangle {
    anchors.fill: parent
    radius: height / 2
    color: b.solid
      ? Qt.rgba(1, 1, 1, area.pressed ? 0.82 : area.containsMouse ? 1.0 : 0.93)
      : b.tinted
        ? Qt.rgba(b.tint.r, b.tint.g, b.tint.b, area.pressed ? 0.34 : area.containsMouse ? 0.26 : 0.16)
        : Qt.rgba(1, 1, 1, area.pressed ? 0.16 : area.containsMouse ? 0.11 : 0.05)
    border.width: b.solid ? 0 : 1
    border.color: b.tinted
      ? Qt.rgba(b.tint.r, b.tint.g, b.tint.b, area.containsMouse ? 0.75 : 0.5)
      : Qt.rgba(1, 1, 1, area.containsMouse ? 0.18 : 0.10)
    Behavior on color { ColorAnimation { duration: Style.duration(140) } }
  }

  Row {
    id: row
    anchors.centerIn: parent
    spacing: 8
    Text {
      id: glyph
      visible: b.icon !== ""
      anchors.verticalCenter: parent.verticalCenter
      text: b.icon
      textFormat: Text.PlainText
      font.family: Icons.font
      font.pixelSize: b.iconSize
      color: b.solid ? "#141416" : b.tinted ? Qt.lighter(b.tint, 1.25) : Qt.rgba(1, 1, 1, 0.9)
      RotationAnimation on rotation {
        running: b.spinning
        loops: Animation.Infinite
        from: 0; to: 360
        duration: 1100
      }
    }
    Text {
      visible: b.label !== ""
      anchors.verticalCenter: parent.verticalCenter
      text: b.label
      textFormat: Text.PlainText
      font.family: b.sans
      font.pixelSize: b.fontSize
      font.weight: Font.DemiBold
      color: b.solid ? "#141416" : b.tinted ? Qt.lighter(b.tint, 1.3) : Qt.rgba(1, 1, 1, 0.92)
    }
  }

  scale: area.pressed ? 0.97 : 1
  Behavior on scale { NumberAnimation { duration: Style.duration(120); easing.type: Easing.OutCubic } }

  MouseArea {
    id: area
    anchors.fill: parent
    hoverEnabled: true
    cursorShape: Qt.PointingHandCursor
    onClicked: if (b.enabled) b.clicked()
  }
}
