import QtQuick
import qs.Commons as Commons
import Quickshell
import Quickshell.Wayland
import Quickshell.Hyprland

// Only the gap is interactive at rest. The larger finger target moves with
// a revealed grip. App scrollbars and other controls stay outside the mask.
PanelWindow {
    id: panel
    required property var controller
    readonly property real unit: screen.width / (screen.width > screen.height ? 1280 : 800)
    readonly property var monitor: Hyprland.monitorFor(screen)
    readonly property int workspace: monitor?.activeWorkspace?.id ?? -1
    property var edges: []
    property string activeKey: ""
    property real along: 0
    property bool dragging: false
    property bool reconcile: false
    property bool pointerHint: false
    property var lastTap: null
    visible: edges.length > 0 && !controller.overview && workspace > 0
    anchors { left: true; top: true; right: true; bottom: true }
    color: "transparent"
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "framework-dividers"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

    function reveal(edge, at, duration, pointer = false) {
        fade.stop()
        pointerHint = pointer
        along = Math.round(Math.max(edge.start + 39*unit, Math.min(edge.end - 39*unit, at)))
        activeKey = edge.key
        if (duration) { fade.interval = duration; fade.start() }
    }
    function clearGrip() {
        fade.stop()
        lastTap = null
        activeKey = ""
    }
    Timer { id: fade; onTriggered: panel.clearGrip() }
    onVisibleChanged: if (!visible) clearGrip()

    function readEdges() {
        if (dragging || !monitor || workspace < 1) return
        const tiles = Hyprland.toplevels.values.map(t => t.lastIpcObject)
            .filter(w => w?.mapped && !w.hidden && w.workspace?.id === workspace && w.monitor === monitor.id)
        if (tiles.length < 2 || tiles.some(w => w.fullscreen || w.pinned)) { edges = []; return }
        const next = []
        for (const a of tiles) for (const b of tiles) {
            if (a === b || a.floating || b.floating || !/^0x[0-9a-f]+$/.test(a.address)) continue
            for (const axis of [0,1]) {
                const cross = 1-axis
                const gap = b.at[axis] - a.at[axis] - a.size[axis]
                const lo = Math.max(a.at[cross], b.at[cross])
                const hi = Math.min(a.at[cross]+a.size[cross],b.at[cross]+b.size[cross])
                if (gap < -2 || gap > 72 || hi-lo < 92*unit) continue
                const pos = b.at[axis] - gap/2
                // Leave the entire footprint of a floating window untouched.
                let spans = [[lo, hi]]
                for (const w of tiles) {
                    const pad = 28*unit
                    if (!w.floating || pos < w.at[axis]-pad || pos > w.at[axis]+w.size[axis]+pad) continue
                    const start = w.at[cross]-pad, end = w.at[cross]+w.size[cross]+pad
                    const remaining = []
                    for (const [l,h] of spans) {
                        if (Math.min(h,start)-l >= 92*unit) remaining.push([l,Math.min(h,start)])
                        if (h-Math.max(l,end) >= 92*unit) remaining.push([Math.max(l,end),h])
                    }
                    spans = remaining
                }
                const min = Math.round((axis ? 130 : 185)*unit)
                const origin = axis ? screen.x : screen.y
                for (let i=0; i<spans.length; ++i) {
                    next.push({id:a.address, key:a.address+"/"+b.address+"/"+axis+"/"+i, axis,
                        line:pos-(axis ? screen.y : screen.x), start:spans[i][0]-origin, end:spans[i][1]-origin,
                        gap:Math.max(12*unit,Math.min(46*unit,gap+2*unit)),
                        low:Math.min(0,min-a.size[axis]), high:Math.max(0,b.size[axis]-min),
                        half:Math.round((b.size[axis]-a.size[axis])/2)})
                }
            }
        }
        if (reconcile || JSON.stringify(edges) !== JSON.stringify(next)) edges = next
        reconcile = false
        if (activeKey && !next.some(e => e.key === activeKey)) clearGrip()
    }
    function sync() { if (!dragging) refresh.restart() }
    onWorkspaceChanged: { edges = []; clearGrip(); sync() }
    onUnitChanged: { clearGrip(); sync() }
    // A layout-only change (e.g. togglesplit) has no window IPC event.
    Timer {
        repeat: true; interval: 550
        running: panel.visible && !panel.dragging
        onTriggered: { Hyprland.refreshToplevels(); update.restart() }
    }
    Component.onCompleted: sync()
    Timer {
        id: refresh
        interval: 110
        onTriggered: { Hyprland.refreshToplevels(); update.restart() }
    }
    Timer { id: update; interval: 45; onTriggered: panel.readEdges() }
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "frameworkedge" && panel.visible && !panel.dragging) {
                if (event.data === "leave") {
                    if (panel.pointerHint && !Array.from({length: grips.count}, (_,i) => grips.itemAt(i))
                        .some(g => g?.lit && g.containsMouse)) panel.clearGrip()
                    return
                }
                const [id, axis, at, kind] = event.data.split(",")
                const edge = panel.edges.find(e => e.id === "0x"+id && e.axis === Number(axis)
                    && Number(at) >= e.start && Number(at) <= e.end)
                if (edge) panel.reveal(edge, Number(at), 1150, kind === "hover")
            }
            if (event.name === "frameworkresize" && !panel.dragging) {
                const [id, dx] = event.data.split(",")
                const edge = panel.edges.find(e => e.id === "0x"+id && e.axis === (Number(dx) ? 0 : 1))
                if (edge) panel.reveal(edge, (edge.start+edge.end)/2, 650)
            }
            if (event.name === "frameworkresize" || /^(openwindow|closewindow|movewindowv2?|workspacev2?|fullscreen|changefloatingmode|configreloaded|monitor|activespecial|pin|togglegroup|moveintogroup|moveoutofgroup|activelayout|activewindowv2|moveworkspacev2)$/.test(event.name)
                || (event.data === "wvkbd" && (event.name === "openlayer" || event.name === "closelayer")))
                panel.sync()
        }
    }

    component Contact: Region {
        required property int index
        readonly property var grip: grips.count > index ? grips.itemAt(index) : null
        Region { item: grip?.track ?? null }
        Region { item: grip?.hit ?? null }
    }
    mask: Region {
        Contact { index: 0 }
        Contact { index: 1 }
        Contact { index: 2 }
        Contact { index: 3 }
        Contact { index: 4 }
        Contact { index: 5 }
    }
    Repeater {
        id: grips
        model: panel.edges.slice(0,6)
        delegate: MouseArea {
            id: grip
            required property var modelData
            readonly property bool vertical: modelData.axis === 0
            readonly property bool lit: panel.activeKey === modelData.key
            readonly property real span: modelData.end-modelData.start
            readonly property real middle: Math.max(39*panel.unit, Math.min(span-39*panel.unit, panel.along-modelData.start))
            readonly property real length: Math.round(span - 24*panel.unit)
            readonly property real breadth: Math.round(60*panel.unit)
            property alias track: track
            property alias hit: hit
            property real origin
            property real from
            property real pressedAt
            property int initialOffset
            property int offset: 0
            property int sent: 0
            property bool moved: false
            property bool rejected: false
            width: vertical ? breadth : Math.round(span)
            height: vertical ? Math.round(span) : breadth
            x: Math.round(vertical ? modelData.line-width/2+offset : modelData.start)
            y: Math.round(vertical ? modelData.start : modelData.line-height/2+offset)
            cursorShape: vertical ? Qt.SplitHCursor : Qt.SplitVCursor
            hoverEnabled: true
            preventStealing: true
            Item {
                id: track
                anchors.centerIn: parent
                width: grip.vertical ? Math.round(grip.modelData.gap) : grip.length
                height: grip.vertical ? grip.length : Math.round(grip.modelData.gap)
            }
            Item {
                id: hit
                // Preview from the app side keeps scrollbars clickable.
                // Enlarge the drag target only after a tap or a press.
                readonly property bool expanded: grip.lit && !panel.pointerHint
                width: expanded ? (grip.vertical ? grip.breadth : Math.round(78*panel.unit)) : 0
                height: expanded ? (grip.vertical ? Math.round(78*panel.unit) : grip.breadth) : 0
                x: Math.round((grip.vertical ? grip.width/2 : grip.middle)-width/2)
                y: Math.round((grip.vertical ? grip.middle : grip.height/2)-height/2)
            }
            function send() {
                const change = offset - sent
                if (!change || panel.workspace !== panel.monitor.activeWorkspace?.id) return
                Hyprland.dispatch('hl.dsp.window.resize({window="address:' + modelData.id +
                    '",relative=true,x=' + (vertical ? change : 0) + ',y=' + (vertical ? 0 : change) + '})')
                sent = offset
            }
            Timer { id: throttle; interval: 16; onTriggered: grip.send() }
            Timer {
                id: hover
                interval: 85
                onTriggered: if (!panel.dragging && grip.containsMouse)
                    panel.reveal(grip.modelData, grip.vertical ? grip.y+grip.mouseY : grip.x+grip.mouseX, 1350, true)
            }
            onEntered: if (!pressed && !panel.dragging) hover.restart()
            onExited: {
                hover.stop()
                if (lit && !pressed && !panel.dragging && panel.pointerHint) {
                    fade.interval = 220
                    fade.restart()
                }
            }
            onPressed: mouse => {
                hover.stop()
                panel.dragging = true
                moved = rejected = false
                pressedAt = Date.now()
                initialOffset = offset
                origin = vertical ? x+mouse.x : y+mouse.y
                from = vertical ? y+mouse.y : x+mouse.x
                panel.reveal(modelData, from, 0)
            }
            onPositionChanged: mouse => {
                const at = vertical ? y+mouse.y : x+mouse.x
                if (!pressed) {
                    if (containsMouse && !panel.dragging && !hover.running) {
                        if (lit && panel.pointerHint) panel.reveal(modelData, at, 1350, true)
                        else if (!lit) hover.start()
                    }
                    return
                }
                if (rejected) return
                const delta = Math.round((vertical ? x+mouse.x : y+mouse.y)-origin)
                if (!moved && Math.abs(at-from) > Math.max(9*panel.unit,Math.abs(delta)*1.35)) {
                    rejected = true
                    panel.clearGrip()
                    return
                }
                if (!moved && Math.abs(delta) < 6*panel.unit) return
                moved = true
                offset = Math.max(modelData.low, Math.min(modelData.high, initialOffset+delta))
                if (!throttle.running) throttle.start()
            }
            function finish() {
                throttle.stop()
                panel.dragging = false
                if (lit) panel.reveal(modelData, from, moved ? 480 : 1100)
                if (sent) panel.reconcile = true
                panel.sync()
            }
            // Decide on the second release. A quick grab after a tap
            // should still drag from the current split, without a jump.
            onReleased: {
                const prev = panel.lastTap
                const now = Date.now()
                panel.lastTap = null
                if (!moved && !rejected && now-pressedAt <= 285) {
                    if (prev?.edge === modelData.key && pressedAt-prev.time < 340
                        && Math.hypot(origin-prev.origin,from-prev.from) < 24*panel.unit) {
                        offset = Math.max(modelData.low,Math.min(modelData.high,modelData.half))
                    } else panel.lastTap = {edge:modelData.key, time:now, origin, from}
                }
                send()
                finish()
            }
            onCanceled: { panel.clearGrip(); finish() }
            Connections {
                target: panel.controller
                function onTouchSequenceChanged() {
                    if (!grip.pressed) return
                    grip.rejected = true
                    panel.clearGrip()
                }
            }
            Component.onDestruction: if (pressed) panel.dragging = false

            // Rotate the decoration alone. The thin line remains visible
            // above and below a finger while the divider is being moved.
            Item {
                id: artwork
                width: Math.round(24*panel.unit)
                height: Math.round(64*panel.unit)
                x: Math.round((grip.vertical ? grip.width/2 : grip.middle)-width/2)
                y: Math.round((grip.vertical ? grip.middle : grip.height/2)-height/2)
                rotation: grip.vertical ? 0 : 90
                opacity: grip.lit ? 1 : 0
                visible: opacity > 0
                scale: grip.lit ? (grip.pressed ? 1.07 : 1) : .95
                Behavior on opacity { NumberAnimation { duration: Commons.Style.duration(grip.lit ? 115 : 95); easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: Commons.Style.duration(125); easing.type: Easing.OutCubic } }
                Rectangle {
                    anchors.centerIn: parent
                    width: Math.max(2,Math.round(3*panel.unit))
                    height: Math.min(grip.span-10*panel.unit,(grip.pressed ? 142 : 92)*panel.unit,
                        2*Math.min(grip.middle,grip.span-grip.middle))
                    color: controller.accent
                    opacity: .8
                    radius: width/2
                    Behavior on height { NumberAnimation { duration: Commons.Style.duration(115); easing.type: Easing.OutCubic } }
                }
                Rectangle {
                    anchors.fill: parent
                    radius: width/2
                    color: controller.background
                    border.width: Math.max(1,Math.round(1.6*panel.unit))
                    border.color: controller.accent
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Math.round(4*panel.unit)
                        color: grip.pressed ? controller.accent : Qt.alpha(controller.accent,.18)
                        radius: width/2
                        Behavior on color { ColorAnimation { duration: Commons.Style.duration(80) } }
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: Math.round(6*panel.unit)
                        Repeater {
                            model: 3
                            Rectangle {
                                width: Math.max(3,Math.round(4*panel.unit))
                                height: width
                                radius: width/2
                                color: grip.pressed ? controller.background : controller.accent
                            }
                        }
                    }
                }
            }
        }
    }
}
