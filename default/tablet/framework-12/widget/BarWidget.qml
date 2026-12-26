import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Ui

BarWidget {
  id: root
  moduleName: "framework.keyboard"
  property bool tabletMode: false
  visible: tabletMode
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  FileView {
    path: Quickshell.env("XDG_RUNTIME_DIR") + "/framework-tablet-" + Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE") + ".mode"
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: root.tabletMode = text().trim() === "on"
    onLoadFailed: root.tabletMode = false
  }

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }
  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    horizontalMargin: 15
    fontSize: 19
    text: "󰌌"
    tooltipText: strings.t("toggle")
    onPressed: function(mouseButton) {
      root.bar.run("$HOME/.local/share/framework-tablet/keyboard toggle")
    }
  }
}
