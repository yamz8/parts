import QtQuick
import QtQuick3D

// One pickable block. Built-in meshes are 100 units on a side, so `size` is
// the scale that makes one of those into the part.
Node {
    id: wrap
    property string slotId: ""
    property color paint: "#888888"
    property vector3d rest: Qt.vector3d(0, 0, 0)
    property vector3d size: Qt.vector3d(0.1, 0.1, 0.1)
    property string shape: "#Cube"
    property bool metal: false

    property real lift: slotId !== "" && slotId === backend.selectedSlot ? 6 : 0
    Behavior on lift {
        NumberAnimation { duration: 140 }
    }
    position: Qt.vector3d(rest.x, rest.y + lift, rest.z)

    Model {
        source: wrap.shape
        scale: wrap.size
        pickable: wrap.slotId !== ""
        objectName: wrap.slotId
        property string slotId: wrap.slotId
        materials: PrincipledMaterial {
            baseColor: wrap.paint
            roughness: wrap.metal ? 0.35 : 0.55
            metalness: wrap.metal ? 0.45 : 0.08
        }
    }
}
