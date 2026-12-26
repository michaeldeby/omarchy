import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.Commons
import qs.Commons as Commons
import qs.Ui

PanelWindow {
    id: panel
    required property var controller
    visible: controller.overview
    anchors { left: true; top: true; bottom: true; right: true }
    color: menu.scrim
    exclusionMode: ExclusionMode.Normal
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "framework-window-overview"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

    readonly property var menu: Commons.Color.menu
    readonly property int current: Hyprland.focusedMonitor?.activeWorkspace?.id ?? 0
    readonly property int pad: Style.spacing.panelPadding
    readonly property int barHeight: Math.max(48, Style.space(48))
    readonly property int rowHeight: Math.max(60, Style.space(64))
    readonly property int gap: Style.spacing.xs
    readonly property var selectedBorder: Border.surfaceSpec("menu", "selected-border", menu.selectedBorder, 0)
    readonly property var windows: {
        if (!visible) return []
        return Hyprland.toplevels.values.filter(t => t.wayland && t.workspace && t.workspace.id > 0)
          .sort((a, b) => Number(b.workspace.id === current) - Number(a.workspace.id === current)
                || a.workspace.id - b.workspace.id)
    }
    readonly property int localCount: windows.filter(w => w.workspace?.id === current).length
    function dismiss() { controller.overview = false }

    component Label: Text {
        textFormat: Text.PlainText
        maximumLineCount: 1
        elide: Text.ElideRight
        color: Commons.Color.menu.text
        font.family: Style.font.menuFamily
        font.pixelSize: Style.font.heading
    }

    MouseArea { anchors.fill: parent; onClicked: panel.dismiss() }
    BorderSurface {
        id: card
        anchors.centerIn: parent
        width: Math.min(Style.space(540), parent.width - 2 * Style.gapsOut)
        height: Math.min(parent.height - 2 * Style.gapsOut,
            2 * (panel.barHeight + panel.pad) + (panel.rowHeight + panel.gap) * Math.max(1, Math.min(6, panel.windows.length)))
        color: panel.menu.background
        radius: Style.cornerRadius
        borderSpec: Border.surfaceSpec("menu", "border", panel.menu.border, Math.max(1, Style.space(2)))
        MouseArea { anchors.fill: parent }

        Item {
            id: header
            anchors { left: parent.left; right: parent.right; top: parent.top
                leftMargin: panel.pad; rightMargin: panel.pad; topMargin: panel.pad - Style.spacing.md }
            height: panel.barHeight
            Label {
                anchors { left: parent.left; leftMargin: Style.space(8); verticalCenter: parent.verticalCenter }
                text: "Vensters"
                font.weight: Font.DemiBold
            }
            Rectangle {
                anchors.right: parent.right
                width: Style.space(104); height: parent.height
                color: apps.pressed ? panel.menu.selectedBackground : "transparent"
                radius: Style.cornerRadius
                Label {
                    anchors.centerIn: parent
                    text: "Apps  ↗"
                    color: panel.menu.selectedText
                }
                MouseArea { id: apps; anchors.fill: parent; onClicked: controller.gesture("apps") }
            }
        }
        Label {
            visible: !panel.windows.length
            anchors.centerIn: parent
            text: "Geen open vensters"
            opacity: 0.7
        }
        ListView {
            id: list
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: footer.top
                leftMargin: panel.pad; rightMargin: panel.pad; topMargin: Style.spacing.md; bottomMargin: Style.spacing.md }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.windows
            spacing: panel.gap
            delegate: Item {
                id: row
                required property var modelData
                readonly property var win: modelData?.wayland ?? null
                readonly property var entry: win?.appId ? DesktopEntries.heuristicLookup(win.appId) : null
                readonly property string name: {
                    if (entry?.name) return entry.name
                    const id = (win?.appId || "Venster").split(".").pop()
                    return id.charAt(0).toUpperCase() + id.slice(1)
                }
                readonly property int workspace: modelData?.workspace?.id ?? 0
                readonly property bool here: workspace === panel.current
                readonly property bool canMove: panel.current > 0 && workspace > 0 &&
                    (!here || panel.localCount > 1) && !modelData?.lastIpcObject?.pinned
                readonly property bool selected: !!win?.activated || dragArea.pressed
                width: ListView.view.width
                height: panel.rowHeight
                clip: true
                function act(target, sequence, close) {
                    if (sequence !== controller.touchSequence || !target || target !== win || !panel.visible) return
                    if (close) target.close()
                    else target.activate()
                    panel.dismiss()
                }
                Rectangle {
                    anchors.right: parent.right
                    width: Math.max(0, -front.x); height: row.height
                    clip: true
                    color: Qt.alpha(Commons.Color.urgent, front.x <= -136 ? 0.4 : 0.18)
                    Label {
                        anchors { right: parent.right; rightMargin: Style.space(14); verticalCenter: parent.verticalCenter }
                        text: front.x <= -136 ? "Laat los" : "Sluiten"
                    }
                }
                BorderSurface {
                    id: front
                    width: row.width; height: row.height
                    radius: Style.cornerRadius
                    color: row.selected ? panel.menu.selectedBackground : "transparent"
                    borderSpec: row.selected ? panel.selectedBorder : Border.none()
                    Behavior on x { enabled: !dragArea.pressed; NumberAnimation { duration: Style.duration(135); easing.type: Easing.OutCubic } }
                    Image {
                        id: icon
                        x: Style.space(12); width: Style.space(28); height: width
                        anchors.verticalCenter: parent.verticalCenter
                        source: Quickshell.iconPath(row.entry?.icon || row.win?.appId || "", true) ||
                                Quickshell.iconPath("application-x-executable", true)
                        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                        fillMode: Image.PreserveAspectFit
                    }
                    Column {
                        anchors { left: icon.right; right: workspaceLabel.left; verticalCenter: parent.verticalCenter
                            leftMargin: Style.space(14); rightMargin: Style.space(10) }
                        spacing: Style.spacing.xs
                        Label {
                            width: parent.width
                            text: row.name
                            font.weight: Font.Medium
                            color: row.selected ? panel.menu.selectedText : panel.menu.text
                        }
                        Label {
                            width: parent.width
                            text: (row.win?.title || "").replace(/[\r\n]+/g, " ")
                            visible: !!text && text !== row.name
                            font.pixelSize: Style.font.subtitle
                            opacity: 0.72
                        }
                    }
                    Label {
                        id: workspaceLabel
                        anchors { right: closeTarget.left; rightMargin: Style.space(8) + transfer.width; verticalCenter: parent.verticalCenter }
                        text: "Werkblad " + row.workspace
                        opacity: 0.72
                        font.pixelSize: Style.font.subtitle
                    }
                    Rectangle {
                        id: closeTarget
                        anchors.right: parent.right
                        width: panel.barHeight + 4; height: parent.height
                        color: closeButton.pressed ? Qt.alpha(Commons.Color.urgent, 0.35) : "transparent"
                        Label { anchors.centerIn: parent; text: "×"; font.pixelSize: Style.font.display; opacity: 0.8 }
                        MouseArea {
                            id: closeButton
                            anchors.fill: parent
                            property var target
                            property int sequence
                            onPressed: { target = row.win; sequence = controller.touchSequence }
                            onClicked: row.act(target, sequence, true)
                        }
                    }
                }
                Rectangle {
                    id: transfer
                    visible: row.canMove
                    width: visible ? Style.space(94) : 0
                    height: panel.barHeight
                    anchors.verticalCenter: parent.verticalCenter
                    x: front.x + row.width - closeTarget.width - width
                    color: moveTap.pressed ? panel.menu.selectedBackground : Qt.alpha(panel.menu.selectedText, 0.09)
                    radius: Style.cornerRadius
                    Label {
                        anchors.centerIn: parent
                        color: panel.menu.selectedText
                        font.pixelSize: Style.font.subtitle
                        text: row.here ? "Apart" : "Hierheen"
                    }
                    MouseArea {
                        id: moveTap
                        anchors.fill: parent
                        property var target
                        property int sequence
                        property int source
                        property int current
                        onPressed: {
                            target = row.win
                            sequence = controller.touchSequence
                            source = row.workspace
                            current = panel.current
                        }
                        onClicked: {
                            if (!panel.visible || !row.canMove || !target || target !== row.win ||
                                sequence !== controller.touchSequence ||
                                current !== panel.current || source !== row.workspace) return
                            const id = String(row.modelData.address).replace(/^0x/,"")
                            if (!/^[0-9a-f]+$/.test(id)) return
                            const to = row.here ? "empty" : String(current)
                            Hyprland.dispatch('hl.dsp.window.move({window="address:0x' + id +
                                '", workspace="' + to + '", follow=false})')
                            panel.dismiss()
                        }
                    }
                }
                MouseArea {
                    id: dragArea
                    width: parent.width - closeTarget.width - transfer.width; height: row.height
                    property var target
                    property int sequence
                    property real startX
                    property real startY
                    property bool moved
                    onPressed: mouse => {
                        startX = mouse.x
                        startY = mouse.y
                        moved = false
                        target = row.win
                        sequence = controller.touchSequence
                    }
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        const dx = mouse.x - startX, dy = Math.abs(mouse.y - startY)
                        if (Math.abs(dx) >= 12 || dy >= 12) moved = true
                        front.x = -dx > 1.5 * dy ? Math.max(-255, dx) : 0
                    }
                    onCanceled: front.x = 0
                    onReleased: mouse => {
                        const dx = mouse.x - startX, dy = Math.abs(mouse.y - startY)
                        front.x = 0
                        if (dx <= -136 && -dx > 1.65 * dy) row.act(target, sequence, true)
                        else if (!moved && Math.abs(dx) < 12 && dy < 12) row.act(target, sequence, false)
                    }
                }
            }
        }
        Row {
            id: footer
            anchors { bottom: parent.bottom; bottomMargin: panel.pad - Style.spacing.md; horizontalCenter: parent.horizontalCenter }
            Repeater {
                model: ["←", "Werkblad " + panel.current, "→"]
                Rectangle {
                    required property int index
                    required property string modelData
                    height: panel.barHeight; width: Style.space(index === 1 ? 142 : 76)
                    radius: Style.cornerRadius
                    color: nav.pressed ? panel.menu.selectedBackground : "transparent"
                    Label {
                        anchors.centerIn: parent
                        text: parent.modelData
                        color: parent.index === 1 ? panel.menu.text : panel.menu.selectedText
                        font.pixelSize: parent.index === 1 ? Style.font.title : Style.font.heading
                    }
                    MouseArea {
                        id: nav
                        anchors.fill: parent
                        onClicked: {
                            if (parent.index === 1) panel.dismiss()
                            else controller.gesture(parent.index === 0 ? "previous" : "next")
                        }
                    }
                }
            }
        }
    }
}
