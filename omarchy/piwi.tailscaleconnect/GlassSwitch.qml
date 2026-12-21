import QtQuick
import qs.Commons

// Interrupteur en verre : rail translucide, pastille blanche ; rail teinté `accent` quand il est
// allumé. `busy` fait respirer la pastille pendant que l'action s'exécute.
Item {
  id: s

  property bool checked: false
  property bool busy: false
  property color accent: "#5ccf99"

  signal toggled()

  implicitWidth: 44
  implicitHeight: 26
  opacity: enabled ? 1 : 0.45

  Rectangle {
    anchors.fill: parent
    radius: height / 2
    color: s.checked ? Qt.rgba(s.accent.r, s.accent.g, s.accent.b, area.containsMouse ? 0.42 : 0.32)
                     : Qt.rgba(1, 1, 1, area.containsMouse ? 0.12 : 0.07)
    border.width: 1
    border.color: s.checked ? Qt.rgba(s.accent.r, s.accent.g, s.accent.b, 0.6) : Qt.rgba(1, 1, 1, 0.14)
    Behavior on color { ColorAnimation { duration: Style.duration(180) } }
  }

  Rectangle {
    id: knob
    width: s.height - 6
    height: width
    radius: width / 2
    y: 3
    x: s.checked ? s.width - width - 3 : 3
    color: s.checked ? "white" : Qt.rgba(1, 1, 1, 0.7)
    Behavior on x { NumberAnimation { duration: Style.duration(180); easing.type: Easing.OutCubic } }
    SequentialAnimation on opacity {
      running: s.busy
      loops: Animation.Infinite
      alwaysRunToEnd: true
      NumberAnimation { to: 0.4; duration: 500; easing.type: Easing.InOutSine }
      NumberAnimation { to: 1.0; duration: 500; easing.type: Easing.InOutSine }
    }
  }

  MouseArea {
    id: area
    anchors.fill: parent
    hoverEnabled: true
    cursorShape: Qt.PointingHandCursor
    onClicked: if (s.enabled && !s.busy) s.toggled()
  }
}
