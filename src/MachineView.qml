import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick3D

Item {
    id: view
    required property string heading
    property string headingNote: ""
    property color headingColor: theme.colors.muted || theme.foreground
    required property string chassis
    required property var parts
    required property real yaw
    required property real pitch
    required property real distance

    signal orbit(real dx, real dy)
    signal zoomed(real delta)
    signal picked(string slotId)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Label {
                text: view.heading
                font.pixelSize: 13
                font.bold: true
                color: theme.colors.muted || theme.foreground
            }
            Label {
                Layout.fillWidth: true
                text: view.headingNote
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                font.pixelSize: 12
                color: view.headingColor
            }
        }

        View3D {
            id: viewport
            Layout.fillWidth: true
            Layout.fillHeight: true
            environment: SceneEnvironment {
                backgroundMode: SceneEnvironment.Transparent
                antialiasingMode: SceneEnvironment.MSAA
            }

            PerspectiveCamera {
                position: Qt.vector3d(0, view.distance * 0.34, view.distance)
                eulerRotation.x: -18
                clipNear: 1
                clipFar: 2000
            }
            DirectionalLight {
                eulerRotation.x: -48
                eulerRotation.y: 28
                brightness: 1.5
            }
            DirectionalLight {
                eulerRotation.x: -16
                eulerRotation.y: -150
                brightness: 0.45
            }

            Node {
                eulerRotation: Qt.vector3d(view.pitch, view.yaw, 0)
                MachineBody {
                    chassis: view.chassis
                    parts: view.parts
                }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                property real lastX: 0
                property real lastY: 0
                property bool dragged: false
                onPressed: function (mouse) {
                    lastX = mouse.x
                    lastY = mouse.y
                    dragged = false
                }
                onPositionChanged: function (mouse) {
                    if (!pressed)
                        return
                    const dx = mouse.x - lastX
                    const dy = mouse.y - lastY
                    if (Math.abs(dx) + Math.abs(dy) > 3)
                        dragged = true
                    lastX = mouse.x
                    lastY = mouse.y
                    view.orbit(dx, dy)
                }
                onClicked: function (mouse) {
                    if (dragged)
                        return
                    const hit = viewport.pick(mouse.x, mouse.y)
                    const slot = hit.objectHit ? hit.objectHit.objectName : ""
                    if (slot !== "")
                        view.picked(slot)
                }
                onWheel: function (wheel) {
                    view.zoomed(wheel.angleDelta.y)
                }
            }
        }
    }
}
