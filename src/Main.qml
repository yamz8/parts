import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 740
    minimumWidth: 960
    minimumHeight: 640
    visible: true
    title: "Parts"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: quitDialog.opened || resetDialog.opened
    property bool ready: false
    property real yaw: -32
    property real pitch: 18
    property real distance: 64

    readonly property var selected: {
        const list = backend.slotList
        const i = backend.selectedIndex
        return i >= 0 && i < list.length ? list[i] : null
    }

    function askQuit() {
        if (backend.dirty)
            quitDialog.open()
        else
            Qt.quit()
    }

    function askReset() {
        if (backend.dirty)
            resetDialog.open()
        else
            backend.resetPlan()
    }

    function turn(dx, dy) {
        yaw += dx * 0.45
        pitch = Math.max(-12, Math.min(55, pitch + dy * 0.3))
    }

    function zoom(delta) {
        distance = Math.max(52, Math.min(220, distance - delta * 0.04))
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: win.askQuit() }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: backend.applyCatalog() }
    Shortcut { sequence: "Return"; enabled: !win.typing; onActivated: backend.applyCatalog() }
    Shortcut { sequence: "Up"; enabled: !win.typing; onActivated: backend.selectRelative(-1) }
    Shortcut { sequence: "Down"; enabled: !win.typing; onActivated: backend.selectRelative(1) }
    Shortcut { sequence: "Left"; enabled: !win.typing; onActivated: backend.selectCatalog(-1) }
    Shortcut { sequence: "Right"; enabled: !win.typing; onActivated: backend.selectCatalog(1) }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: win.askReset() }
    Shortcut { sequence: "Ctrl+S"; onActivated: backend.savePlan("") }
    Shortcut { sequence: "A"; enabled: !win.typing; onActivated: win.yaw -= 12 }
    Shortcut { sequence: "D"; enabled: !win.typing; onActivated: win.yaw += 12 }

    // Hyprland sizes the window once it is on screen, so the first frames are
    // the size asked for and then the real one. Hold the content until that settles.
    Timer {
        interval: 80
        running: true
        onTriggered: win.ready = true
    }
    onWidthChanged: settle.restart()
    Timer {
        id: settle
        interval: 60
        onTriggered: win.ready = true
    }

    Item {
        anchors.fill: parent
        opacity: win.ready ? 1 : 0
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.preferredWidth: 280
                Layout.fillHeight: true
                color: theme.colors.lighter_background || theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 6

                    Label {
                        text: "Parts"
                        font.pixelSize: 22
                        font.bold: true
                    }
                    Label {
                        objectName: "machineName"
                        Layout.fillWidth: true
                        text: backend.machineName
                        elide: Text.ElideRight
                        color: theme.colors.muted || theme.foreground
                    }
                    Label {
                        text: backend.chassis === "laptop" ? qsTr("Notebook") : backend.chassis === "desktop" ? qsTr("Desktop") : qsTr("Computer")
                        color: theme.colors.muted || theme.foreground
                        font.pixelSize: 12
                    }

                    ListView {
                        id: slotList
                        objectName: "slots"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: backend.slotList
                        currentIndex: backend.selectedIndex
                        highlightMoveDuration: 0

                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            width: slotList.width
                            height: 52
                            radius: Math.min(4, theme.radius)
                            color: index === slotList.currentIndex ? theme.colors.selection : "transparent"

                            Rectangle {
                                width: 3
                                height: parent.height - 16
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                visible: modelData.changed
                                color: modelData.blocked ? theme.colors.red : theme.accent
                                radius: 1
                            }

                            Column {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 10
                                anchors.topMargin: 7
                                spacing: 1
                                Label {
                                    text: modelData.label
                                    font.pixelSize: 11
                                    color: modelData.blocked ? theme.colors.red : (theme.colors.muted || theme.foreground)
                                }
                                Label {
                                    width: slotList.width - 28
                                    text: modelData.empty ? qsTr("Empty") : (modelData.changed ? modelData.plannedName : modelData.installedName)
                                    elide: Text.ElideRight
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: backend.selectIndex(index)
                            }
                        }
                    }

                    Label {
                        objectName: "notice"
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: backend.notice
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Drag to turn. Scroll to zoom.")
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    MachineView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        heading: qsTr("Current")
                        chassis: backend.chassis
                        parts: backend.installed
                        yaw: win.yaw
                        pitch: win.pitch
                        distance: win.distance
                        onOrbit: (dx, dy) => win.turn(dx, dy)
                        onZoomed: (delta) => win.zoom(delta)
                        onPicked: (slotId) => backend.selectSlot(slotId)
                    }
                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        color: theme.colors.selection
                    }
                    MachineView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        heading: qsTr("Planned")
                        headingNote: backend.blocked ? qsTr("Cannot work") : backend.dirty ? qsTr("Changed") : qsTr("Matches this computer")
                        headingColor: backend.blocked ? theme.colors.red : backend.dirty ? theme.accent : (theme.colors.muted || theme.foreground)
                        chassis: backend.plannedChassis
                        parts: backend.planned
                        yaw: win.yaw
                        pitch: win.pitch
                        distance: win.distance
                        onOrbit: (dx, dy) => win.turn(dx, dy)
                        onZoomed: (delta) => win.zoom(delta)
                        onPicked: (slotId) => backend.selectSlot(slotId)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 236
                    color: theme.colors.lighter_background || theme.background

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                objectName: "selectedLabel"
                                text: win.selected ? win.selected.label : ""
                                font.pixelSize: 18
                                font.bold: true
                            }
                            Label {
                                Layout.fillWidth: true
                                text: {
                                    if (!win.selected)
                                        return ""
                                    if (win.selected.empty)
                                        return qsTr("Nothing here yet")
                                    if (win.selected.changed)
                                        return qsTr("Now %1. Planned: %2").arg(win.selected.installedName).arg(win.selected.plannedName)
                                    return win.selected.installedName
                                }
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignRight
                                color: theme.colors.muted || theme.foreground
                            }
                        }

                        Label {
                            objectName: "warnings"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: backend.warningText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: backend.blocked ? theme.colors.red : theme.colors.yellow
                        }
                        Label {
                            objectName: "preview"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: backend.previewText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: backend.previewBlocked ? theme.colors.red : (theme.colors.muted || theme.foreground)
                        }

                        ListView {
                            id: catalog
                            objectName: "catalog"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 68
                            orientation: ListView.Horizontal
                            clip: true
                            spacing: 8
                            model: backend.catalog
                            currentIndex: backend.catalogIndex
                            highlightMoveDuration: 0

                            delegate: Rectangle {
                                required property int index
                                required property var modelData
                                width: 196
                                height: 64
                                radius: Math.min(4, theme.radius)
                                color: index === catalog.currentIndex ? theme.colors.selection : "transparent"
                                border.color: modelData.blocked ? theme.colors.red : "transparent"
                                border.width: 1

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 2
                                    Label {
                                        width: parent.width
                                        text: modelData.name
                                        wrapMode: Text.Wrap
                                        maximumLineCount: 2
                                        elide: Text.ElideRight
                                        font.pixelSize: 12
                                    }
                                    Label {
                                        width: parent.width
                                        text: modelData.summary
                                        elide: Text.ElideRight
                                        font.pixelSize: 11
                                        color: theme.colors.muted || theme.foreground
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: backend.selectCatalog(index - backend.catalogIndex)
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Button {
                                id: swapButton
                                objectName: "swapButton"
                                text: backend.actionLabel
                                highlighted: true
                                enabled: backend.catalog.length > 0
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                onClicked: backend.applyCatalog()
                                contentItem: Label {
                                    text: swapButton.text
                                    font: swapButton.font
                                    color: theme.accentForeground
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                            Button {
                                objectName: "revertButton"
                                text: qsTr("Revert")
                                enabled: backend.canRevert
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                onClicked: backend.revertSlot()
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                objectName: "status"
                                text: backend.status
                                color: theme.colors.muted || theme.foreground
                            }
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            implicitWidth: 460
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Swap in the chosen part") },
                    { keys: "Up / Down", action: qsTr("Select the previous or next part") },
                    { keys: "Left / Right", action: qsTr("Choose the previous or next upgrade") },
                    { keys: "A / D", action: qsTr("Turn the model") },
                    { keys: "R", action: qsTr("Reset the plan") },
                    { keys: "Ctrl+S", action: qsTr("Save the plan") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 16
                    Label {
                        Layout.preferredWidth: 108
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.action
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    Dialog {
        id: quitDialog
        objectName: "quitDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Save this plan?")
        standardButtons: Dialog.Save | Dialog.Discard | Dialog.Cancel
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onAccepted: {
            if (backend.savePlan(""))
                Qt.quit()
        }
        onDiscarded: Qt.quit()

        ColumnLayout {
            implicitWidth: 360
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                text: qsTr("This plan has unsaved changes.")
                wrapMode: Text.Wrap
            }
        }
    }

    Dialog {
        id: resetDialog
        objectName: "resetDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Discard this plan?")
        standardButtons: Dialog.Discard | Dialog.Cancel
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onDiscarded: backend.resetPlan()

        ColumnLayout {
            implicitWidth: 360
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                text: qsTr("The planned build goes back to the parts in this computer.")
                wrapMode: Text.Wrap
            }
        }
    }
}
