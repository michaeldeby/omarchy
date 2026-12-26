import QtQuick
import qs.Commons as Commons
import qs.Ui
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland
import Quickshell.Wayland

ShellRoot {
    id: root
    readonly property string panel: Quickshell.env("OMARCHY_TEST_HEADLESS_ACTIVE") === "1" ? "HEADLESS-1" : "eDP-1"
    property bool keyboardUp: true
    readonly property color accent: Commons.Color.accent
    readonly property color background: Commons.Color.background
    readonly property color foreground: Commons.Color.menu.text
    readonly property color surface: Qt.alpha(Commons.Color.menu.text, 0.18)
    property bool overview: false
    property int touchSequence: 0
    property string intent: ""
    property int progress: 0
    property string address: ""
    property var target: null
    function clearHint() {
        intent = ""
        progress = 0
        target = null
        address = ""
        expiry.stop()
    }
    Timer { id: expiry; interval: 2100; onTriggered: root.clearHint() }
    function feedback(data) {
        if (data === "clear") { clearHint(); return }
        const [action, amount, id] = data.split(",")
        if (action === "close") {
            if (overview) { clearHint(); return }
            const win = Hyprland.toplevels.values.find(t => String(t.address).replace(/^0x/,"") === id)
            if (!win?.wayland || !win.wayland.activated) { clearHint(); return }
            target = win.wayland
            address = id
        }
        intent = action
        progress = Number(amount)
        expiry.restart()
    }

    function gesture(action) {
        if (action.startsWith("close,")) {
            const win = target
            const armed = !overview && intent === "close" && progress === 100
                && action === "close," + address && win && win.activated
            clearHint()
            if (armed) win.close()
            return
        }
        if (action === "overview") {
            Hyprland.refreshToplevels()
            overview = !overview
            return
        }
        overview = false
        if (action === "apps")
            Quickshell.execDetached(["omarchy-shell", "omarchy.dock", "apps"])
        else if (action === "previous" || action === "next") {
            const step = action === "previous" ? "r-1" : "r+1"
            Hyprland.dispatch('hl.dsp.focus({ workspace = "' + step + '" })')
        }
    }

    // A resize replaces the keyboard surface. Its old close event can
    // arrive after the new open event, so reconcile once the burst settles.
    Timer {
        id: syncLayers
        interval: 110
        onTriggered: {
            if (readLayers.running) restart()
            else readLayers.running = true
        }
    }
    Process {
        id: readLayers
        command: ["hyprctl", "-j", "layers"]
        running: true
        stdout: StdioCollector {
            onStreamFinished: {
                const output = JSON.parse(text)[root.panel]
                root.keyboardUp = !!output && Object.values(output.levels).some(
                    layers => layers.some(layer => layer.namespace === "wvkbd"))
            }
        }
    }
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "frameworkresize" && !root.overview) {
                const [id, dx, dy] = event.data.split(",")
                if (!/^[a-f0-9]+$/.test(id) || !/^-?\d+$/.test(dx) || !/^-?\d+$/.test(dy)) return
                Hyprland.dispatch('hl.dsp.window.resize({window="address:0x' + id
                    + '",relative=true,x=' + dx + ',y=' + dy + '})')
                return
            }
            if (event.name === "frameworkmultitouch") root.touchSequence++
            if (event.name === "frameworkprogress") root.feedback(event.data)
            if (event.name === "frameworkswipe") {
                root.gesture(event.data)
                return
            }
            if (event.data !== "wvkbd") return
            if (event.name === "openlayer") root.keyboardUp = true
            if (event.name === "openlayer" || event.name === "closelayer") syncLayers.restart()
        }
    }
    Variants {
        model: Quickshell.screens.filter(s => s.name === root.panel)
        PanelWindow {
            required property var modelData
            screen: modelData
            visible: root.intent !== ""
            anchors.top: true
            exclusionMode: ExclusionMode.Ignore
            margins.top: 48
            implicitWidth: 350
            implicitHeight: 58
            color: "transparent"
            mask: Region {}
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
            WlrLayershell.namespace: "framework-gesture-hint"
            BorderSurface {
                anchors.fill: parent
                radius: Commons.Style.cornerRadius
                readonly property bool closing: root.intent === "close"
                readonly property bool ready: root.progress === 100
                color: closing && ready ? "#a63043" : root.background
                borderSpec: closing ? Commons.Border.flat(Commons.Color.urgent, 2)
                    : Commons.Border.surfaceSpec("menu", "border", Commons.Color.menu.border, 2)
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 10
                    font { family: Commons.Style.font.menuFamily; pixelSize: Commons.Style.font.heading; weight: Font.Medium }
                    color: parent.closing && parent.ready ? "white" : root.foreground
                    text: parent.closing ? (parent.ready ? "Laat los om te sluiten" : "↓  Verder vegen om te sluiten")
                        : root.intent === "next" ? "←   Volgend werkblad"
                        : root.intent === "previous" ? "Vorig werkblad   →" : "↑   Vensters"
                }
                Rectangle {
                    x: 30; y: 41; width: parent.width - 60; height: 5; radius: 3
                    color: root.surface
                    Rectangle {
                        width: parent.width * root.progress / 100
                        height: 5; radius: 3
                        color: root.intent === "close" ? (root.progress === 100 ? "white" : "#e86468") : root.accent
                    }
                }
            }
        }
    }

    FileView {
        path: Quickshell.env("HOME") + "/.local/state/omarchy/current/theme.generation"
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            Commons.Color.colorsFile.reload()
            Commons.Color.shellFile.reload()
            Commons.Style.scheduleRefresh()
        }
    }
    Variants {
        model: Quickshell.screens.filter(s => s.name === root.panel)
        Dividers { required property var modelData; screen: modelData; controller: root }
    }
    Variants {
        model: Quickshell.screens.filter(s => s.name === root.panel)
        EditMenu { required property var modelData; screen: modelData; controller: root }
    }
    Variants {
        model: Quickshell.screens.filter(s => s.name === root.panel)
        WindowOverview {
            required property var modelData
            screen: modelData
            controller: root
        }
    }
    Variants {
        model: Quickshell.screens.filter(s => s.name === root.panel)
        PanelWindow {
            required property var modelData
            screen: modelData
            readonly property real factor: modelData.width / (modelData.width > modelData.height ? 1280 : 800)
            onFactorChanged: syncLayers.restart()
            // Keep the touch surface alive through release when a hold opens the overview.
            visible: true
            anchors.bottom: true
            implicitWidth: root.keyboardUp ? modelData.width : Math.round(216 * factor)
            implicitHeight: Math.round(76 * factor)
            color: "transparent"
            exclusionMode: ExclusionMode.Ignore
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.namespace: "framework-keyboard-handle"
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

            Rectangle {
                anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
                height: swipe.height
                color: root.background
                visible: root.keyboardUp
            }

            // The input strip stays at the edge as the marker follows the finger.
            mask: Region { item: swipe }
            MouseArea {
                id: swipe
                anchors.bottom: parent.bottom
                width: parent.width
                height: Math.round(20 * factor)
                preventStealing: true
                property real originX
                property real originY
                property bool held
                readonly property real lift: pressed ? Math.max(0, originY - mouseY) : 0
                readonly property real shift: pressed ? Math.min(50, Math.max(-50, mouseX - originX)) : 0
                onPressed: mouse => {
                    held = false
                    originX = mouse.x
                    originY = mouse.y
                }
                Timer {
                    id: pauseUp
                    interval: 340
                    property real lastY
                    property real lastX
                    onTriggered: {
                        if (!swipe.pressed || swipe.held) return
                        swipe.held = true
                        root.gesture("overview")
                    }
                }
                onPositionChanged: mouse => {
                    if (!pressed || held) return
                    const dy = originY - mouse.y
                    const dx = mouse.x - originX
                    if (dy < 42 * factor || dy <= Math.abs(dx)) pauseUp.stop()
                    else if (!pauseUp.running || Math.abs(mouse.y - pauseUp.lastY) > 7
                            || Math.abs(mouse.x - pauseUp.lastX) > 7) {
                        pauseUp.lastX = mouse.x
                        pauseUp.lastY = mouse.y
                        pauseUp.restart()
                    }
                }
                onCanceled: pauseUp.stop()
                pressAndHoldInterval: 480
                onPressAndHold: {
                    if (held || pauseUp.running) return
                    held = true
                    root.gesture("overview")
                }
                onReleased: mouse => {
                    pauseUp.stop()
                    if (held) return
                    const dy = originY - mouse.y
                    const dx = mouse.x - originX
                    if (dy >= 42 * factor && dy > Math.abs(dx)) {
                        if (dy >= 210 * factor) root.gesture("apps")
                        else if (root.keyboardUp) root.gesture("overview")
                        else Quickshell.execDetached([Quickshell.shellDir + "/keyboard", "show"])
                    } else if (Math.abs(dx) >= 66 * factor && Math.abs(dy) <= 36 * factor)
                        root.gesture(dx < 0 ? "next" : "previous")
                }
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.keyboardUp || !root.overview
                anchors.horizontalCenterOffset: swipe.shift
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4 * factor + Math.min(50 * factor, swipe.lift)
                width: (swipe.pressed ? 100 : 80) * factor
                height: 10 * factor
                radius: height / 2
                color: root.background
                opacity: swipe.pressed ? 1 : 0.9
                Behavior on width { NumberAnimation { duration: 85 } }
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width - 8 * factor
                    height: 4 * factor
                    radius: height / 2
                    color: root.accent
                }
            }
        }
    }
}
