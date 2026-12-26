import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons as Commons
import qs.Ui

// Foot has no native touch edit menu. The small layer never takes keyboard
// focus and the first tap outside it still goes straight to the application.
PanelWindow {
    id: panel
    required property var controller
    readonly property real unit: screen.width / (screen.width > screen.height ? 1280 : 800)
    readonly property var menu: Commons.Color.menu
    readonly property int pad: Math.round(5*unit)
    property string token: ""
    property bool copy: false
    property bool paste: false
    property real atX: 0
    property real atY: 0
    property real topLimit: 0
    property real bottomLimit: screen.height
    readonly property bool above: atY - 38*unit - implicitHeight >= topLimit + 6*unit
    readonly property string program: decodeURIComponent(Qt.resolvedUrl("edit").toString().replace(/^file:\/\//,""))
    visible: token !== "" && !controller.overview
    anchors { left: true; top: true }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    WlrLayershell.namespace: "framework-edit"
    color: "transparent"
    implicitWidth: (copy ? copyKey.width : 0) + (paste ? pasteKey.width : 0) + 2*pad + (copy && paste ? 1 : 0)
    implicitHeight: Math.round(60*unit)
    margins.left: Math.round(Math.max(8*unit,Math.min(screen.width-implicitWidth-8*unit,atX-implicitWidth/2)))
    margins.top: Math.round(Math.max(topLimit+6*unit,Math.min(bottomLimit-implicitHeight-6*unit,
        above ? atY-38*unit-implicitHeight : atY+42*unit)))
    onUnitChanged: token = ""

    function offer(data) {
        token = ""
        if (!/^[0-9]+(,[0-9]+){4},[01],[01]$/.test(data) || controller.overview) return
        const [serial, x, y, top, bottom, c, p] = data.split(",")
        if (Number(bottom)-Number(top) < implicitHeight+12*unit || (c === "0" && p === "0")) return
        atX = Number(x)
        atY = Number(y)
        topLimit = Number(top)
        bottomLimit = Number(bottom)
        copy = c === "1"
        paste = p === "1"
        token = serial
    }
    function run(action) {
        if (!visible || !token) return
        const serial = token
        token = ""
        Quickshell.execDetached([program, action, serial])
    }
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "frameworkedit") panel.offer(event.data)
            else if (/^(workspacev2?|activewindowv2|configreloaded|fullscreen|frameworkmultitouch|frameworkswipe|monitoraddedv2|monitorremovedv2)$/.test(event.name)
                || (event.data === "wvkbd" && (event.name === "openlayer" || event.name === "closelayer")))
                panel.token = ""
        }
    }

    component Option: MouseArea {
        id: option
        required property string label
        required property string action
        property real px
        property real py
        property bool canceledTap: false
        width: Math.round((action === "copy" ? 150 : 136)*panel.unit)
        height: panel.implicitHeight - 2*panel.pad
        hoverEnabled: true
        preventStealing: true
        onPressed: mouse => { px = mouse.x; py = mouse.y; canceledTap = false }
        onPositionChanged: mouse => {
            if (pressed && Math.hypot(mouse.x-px,mouse.y-py) > 16*panel.unit) canceledTap = true
        }
        onClicked: if (!canceledTap) panel.run(action)
        Accessible.role: Accessible.Button
        Accessible.name: label
        Rectangle {
            anchors.fill: parent
            radius: Commons.Style.cornerRadius
            color: option.pressed && !option.canceledTap ? panel.menu.selectedBackground
                : option.containsMouse ? Qt.alpha(panel.controller.accent,.1) : "transparent"
        }
        Text {
            anchors.centerIn: parent
            font { family: Commons.Style.font.menuFamily; pixelSize: Math.round(17*panel.unit); weight: Font.Medium }
            textFormat: Text.PlainText
            color: option.pressed && !option.canceledTap ? panel.menu.selectedText : panel.menu.text
            text: option.label
        }
    }
    BorderSurface {
        anchors.fill: parent
        color: panel.menu.background
        radius: Commons.Style.cornerRadius
        borderSpec: Commons.Border.surfaceSpec("menu","border",panel.menu.border,2)
        Row {
            x: panel.pad; y: panel.pad
            Option { id: copyKey; visible: panel.copy; label: "Kopiëren"; action: "copy" }
            Item {
                visible: panel.copy && panel.paste
                width: 1; height: copyKey.height
                Rectangle { anchors.centerIn: parent; width: 1; height: Math.round(24*panel.unit); color: panel.controller.surface }
            }
            Option { id: pasteKey; visible: panel.paste; label: "Plakken"; action: "paste" }
        }
        Rectangle {
            width: Math.round(25*panel.unit); height: Math.max(2,Math.round(3*panel.unit))
            x: Math.max(12*panel.unit,Math.min(parent.width-width-12*panel.unit,panel.atX-panel.margins.left-width/2))
            y: panel.above ? parent.height-height : 0
            color: panel.controller.accent
        }
    }
}
