import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// Use Omarchy's own filter and key navigation. Only the touchscreen needs
// a larger tap target, an explicit clear action and the on-screen keyboard.
Item {
  id: search
  required property var overlay
  required property var receiver
  required property string query
  required property string owner
  signal clearRequested()
  signal insertRequested(string value)
  // Only read on an explicit paste, then immediately discard the temporary text.
  TextInput { id: insertion; visible: false; maximumLength: 256 }
  function paste() {
    const replace = editing && query.length > 0
    editing = false
    insertion.clear()
    insertion.paste()
    const value = insertion.text.replace(/[\r\n]+/g, " ")
    insertion.clear()
    if (!value) return
    if (replace) clearRequested()
    insertRequested(value)
  }
  function copyQuery() {
    editing = false
    if (!query) return
    insertion.text = query
    insertion.selectAll()
    insertion.copy()
    insertion.clear()
  }
  property bool editing: false
  property point contact
  readonly property real unit: overlay?.screen ? overlay.screen.width / (overlay.screen.width > overlay.screen.height ? 1280 : 800) : 1
  onQueryChanged: editing = false
  onTabletChanged: if (!tablet) editing = false
  onEnabledChanged: if (!enabled) editing = false
  onUnitChanged: editing = false
  Timer { id: expiry; interval: 7000; onTriggered: search.editing = false }
  property bool folded: false
  readonly property bool tablet: folded && overlay.screen?.name ===
    (Quickshell.env("OMARCHY_TEST_HEADLESS_ACTIVE") === "1" ? "HEADLESS-1" : "eDP-1")
  readonly property string program: Quickshell.env("HOME") + "/.local/share/framework-tablet/keyboard"
  property bool requested: false
  visible: tablet
  function release() {
    editing = false
    if (requested) Quickshell.execDetached([program, "search-hide", owner])
    requested = false
  }
  Connections {
    target: search.overlay
    function onSurfaceReadyChanged() {
      if (search.tablet && search.overlay.surfaceReady) {
        Qt.callLater(function() {
          if (search.tablet && search.overlay.surfaceReady && search.overlay.scaleReady)
            search.overlay.revealFallbackReady = true
        })
      }
    }
    function onShownChanged() { if (!search.overlay.shown) search.release() }
  }
  FileView {
    path: Quickshell.env("XDG_RUNTIME_DIR") + "/framework-tablet-" + Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE") + ".mode"
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: search.folded = text().trim() === "on"
    onLoadFailed: search.folded = false
  }
  MouseArea {
    anchors.fill: parent
    anchors.rightMargin: clear.visible ? clear.width : 0
    pressAndHoldInterval: 460
    onPressAndHold: mouse => {
      if (!search.tablet || !search.overlay.shown) return
      search.contact = search.mapToItem(search.overlay.contentItem, mouse.x, 0)
      search.editing = true
      expiry.restart()
      mouse.accepted = true
    }
    onClicked: {
      if (search.editing) return
      search.receiver.forceActiveFocus()
      search.requested = true
      Quickshell.execDetached([search.program, "search-show", search.owner])
    }
  }
  Rectangle {
    id: clear
    visible: search.query.length > 0
    anchors.right: parent.right
    height: parent.height
    width: height
    radius: Style.cornerRadius
    color: clearTap.pressed ? Commons.Color.menu.selectedBackground : Commons.Color.menu.background
    Text {
      anchors.centerIn: parent
      textFormat: Text.PlainText
      text: "×"
      color: Commons.Color.menu.selectedText
      font.family: Style.font.menuFamily
      font.pixelSize: Style.font.title
    }
    MouseArea {
      id: clearTap
      anchors.fill: parent
      onClicked: {
        search.clearRequested()
        search.receiver.forceActiveFocus()
      }
    }
  }

  // These panels filter a list using a single search term. A long press
  // selects that term and shows the actions right next to the field.
  TextMetrics {
    id: measure
    font.family: Style.font.menuFamily
    font.pixelSize: Style.font.heading
    text: search.query
  }
  Rectangle {
    visible: search.editing && !!search.query
    x: search.owner === "dock" ? Style.spacing.controlPaddingX : 0
    width: Math.min(measure.advanceWidth, parent.width-clear.width-x)
    height: Math.min(parent.height,Style.font.heading*1.6)
    anchors.verticalCenter: parent.verticalCenter
    color: Qt.alpha(Commons.Color.accent,.28)
    radius: Style.cornerRadius
  }
  component Option: MouseArea {
    id: option
    required property string label
    width: Math.round(140*search.unit)
    height: Math.round(50*search.unit)
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: label
    Rectangle {
      anchors.fill: parent
      color: option.pressed ? Commons.Color.menu.selectedBackground
        : option.containsMouse ? Qt.alpha(Commons.Color.accent,.12) : "transparent"
      radius: Style.cornerRadius
    }
    Text {
      anchors.centerIn: parent
      textFormat: Text.PlainText
      text: option.label
      font { family: Style.font.menuFamily; pixelSize: Math.round(17*search.unit); weight: Font.Medium }
      color: option.pressed ? Commons.Color.menu.selectedText : Commons.Color.menu.text
    }
  }
  Item {
    parent: search.overlay?.contentItem ?? search
    anchors.fill: parent
    z: 80
    visible: search.editing && search.tablet && search.overlay.shown && search.enabled
    MouseArea {
      anchors.fill: parent
      onPressed: mouse => {
        search.editing = false
        mouse.accepted = false
      }
    }
    BorderSurface {
      id: actions
      readonly property int pad: Math.round(5*search.unit)
      readonly property bool above: search.contact.y > height+12*search.unit
      x: Math.round(Math.max(8,Math.min(parent.width-width-8,search.contact.x-width/2)))
      y: Math.round(above ? search.contact.y-height-8*search.unit :
        Math.min(parent.height-height-8,search.contact.y+search.height+8*search.unit))
      width: row.width+2*pad
      height: row.height+2*pad
      color: Commons.Color.menu.background
      radius: Style.cornerRadius
      borderSpec: Border.surfaceSpec("menu","border",Commons.Color.menu.border,2)
      MouseArea { anchors.fill: parent }
      Row {
        id: row
        anchors.centerIn: parent
        Option { visible: !!search.query; label: "Kopiëren"; onClicked: search.copyQuery() }
        Item {
          width: 1; height: pasteKey.height; visible: !!search.query
          Rectangle {
            anchors.centerIn: parent
            width: 1; height: Math.round(24*search.unit)
            color: Qt.alpha(Commons.Color.menu.text,.2)
          }
        }
        Option { id: pasteKey; label: "Plakken"; onClicked: search.paste() }
      }
      Rectangle {
        width: Math.round(25*search.unit); height: Math.max(2,Math.round(3*search.unit))
        x: Math.max(12,Math.min(parent.width-width-12,search.contact.x-actions.x-width/2))
        y: actions.above ? parent.height-height : 0
        color: Commons.Color.accent
      }
    }
  }
}
