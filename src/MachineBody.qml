import QtQuick
import QtQuick3D

// The computer, opened so the parts can be told apart. A notebook and a
// desktop are different meshes; the planned side can switch when the board does.
Node {
    id: body
    required property string chassis
    required property var parts

    function part(slot) {
        if (!parts)
            return null
        for (let i = 0; i < parts.length; ++i)
            if (parts[i].slot === slot)
                return parts[i]
        return null
    }

    function colorFor(part, fallback) {
        if (!part)
            return fallback
        if (part.blocked)
            return theme.colors.red
        if (part.slot === backend.selectedSlot)
            return theme.accent
        if (part.changed)
            return theme.colors.yellow
        return fallback
    }

    readonly property color shell: theme.light ? Qt.darker(theme.colors.selection, 1.25) : theme.colors.selection
    readonly property color deck: theme.light ? Qt.darker(theme.background, 1.08) : Qt.lighter(theme.background, 1.35)
    readonly property color screen: theme.colors.blue
    readonly property color board: theme.colors.green
    readonly property color silicon: theme.colors.muted
    readonly property color memory: theme.colors.cyan
    readonly property color storage: theme.colors.magenta
    readonly property color power: theme.colors.orange

    Node {
        visible: body.chassis === "laptop"

        PartMesh {
            rest: Qt.vector3d(0, 0, 2)
            size: Qt.vector3d(0.34, 0.02, 0.24)
            paint: body.shell
            metal: true
        }
        PartMesh {
            rest: Qt.vector3d(0, 2.2, 6)
            size: Qt.vector3d(0.31, 0.006, 0.12)
            paint: body.deck
        }
        PartMesh {
            rest: Qt.vector3d(0, 2.7, 5)
            size: Qt.vector3d(0.24, 0.004, 0.08)
            paint: theme.light ? "#2a2a2e" : "#1a1a1e"
        }
        PartMesh {
            rest: Qt.vector3d(0, 2.8, 9)
            size: Qt.vector3d(0.08, 0.003, 0.05)
            paint: theme.colors.muted
        }

        // The lid rotates about the hinge, not about its own center.
        Node {
            position: Qt.vector3d(0, 1.4, -10)
            eulerRotation.x: -64
            PartMesh {
                rest: Qt.vector3d(0, 10, 0)
                size: Qt.vector3d(0.34, 0.2, 0.008)
                paint: body.shell
                metal: true
            }
            PartMesh {
                rest: Qt.vector3d(0, 10, 0.5)
                size: Qt.vector3d(0.3, 0.16, 0.004)
                paint: body.screen
            }
        }

        PartMesh {
            slotId: "board"
            rest: Qt.vector3d(0, 1.6, -2)
            size: Qt.vector3d(0.26, 0.004, 0.1)
            paint: body.colorFor(body.part("board"), body.board)
        }
        PartMesh {
            slotId: "cpu"
            rest: Qt.vector3d(-5, 2.4, -3)
            size: Qt.vector3d(0.045, 0.01, 0.045)
            paint: body.colorFor(body.part("cpu"), body.silicon)
            metal: true
        }
        PartMesh {
            slotId: "memory"
            rest: Qt.vector3d(1.5, 3.2, -4)
            size: Qt.vector3d(0.01, 0.028, 0.07)
            paint: body.colorFor(body.part("memory"), body.memory)
        }
        PartMesh {
            slotId: "memory"
            rest: Qt.vector3d(3.4, 3.2, -4)
            size: Qt.vector3d(0.01, 0.028, 0.07)
            paint: body.colorFor(body.part("memory"), body.memory)
        }
        PartMesh {
            slotId: "gpu"
            rest: Qt.vector3d(-5, 2.2, 1)
            size: Qt.vector3d(0.03, 0.006, 0.03)
            paint: body.colorFor(body.part("gpu"), theme.colors.blue)
        }
        PartMesh {
            slotId: body.part("drive0") ? "drive0" : "drive"
            visible: body.part("drive0") !== null || body.part("drive") !== null
            rest: Qt.vector3d(7, 2.2, 2)
            size: Qt.vector3d(0.08, 0.004, 0.022)
            paint: body.colorFor(body.part("drive0") || body.part("drive"), body.storage)
        }
        PartMesh {
            slotId: "add-drive"
            visible: body.part("add-drive") !== null
            rest: Qt.vector3d(7, 3.4, 5)
            size: Qt.vector3d(0.08, 0.004, 0.022)
            paint: body.colorFor(body.part("add-drive"), body.storage)
        }
        PartMesh {
            rest: Qt.vector3d(-8, 1.8, 5)
            size: Qt.vector3d(0.1, 0.012, 0.07)
            paint: body.power
        }
        PartMesh {
            slotId: "add-gpu"
            visible: body.part("add-gpu") !== null
            rest: Qt.vector3d(26, 4, 2)
            size: Qt.vector3d(0.1, 0.12, 0.16)
            paint: body.colorFor(body.part("add-gpu"), theme.colors.orange)
            metal: true
        }
    }

    Node {
        visible: body.chassis !== "laptop"

        PartMesh {
            rest: Qt.vector3d(0, 0, 0)
            size: Qt.vector3d(0.42, 0.012, 0.42)
            paint: body.shell
            metal: true
        }
        PartMesh {
            rest: Qt.vector3d(0, 18, -20)
            size: Qt.vector3d(0.42, 0.36, 0.012)
            paint: body.shell
            metal: true
        }
        PartMesh {
            rest: Qt.vector3d(-20, 18, 0)
            size: Qt.vector3d(0.012, 0.36, 0.42)
            paint: body.deck
        }
        PartMesh {
            slotId: "board"
            rest: Qt.vector3d(-4, 16, -18)
            size: Qt.vector3d(0.22, 0.26, 0.008)
            paint: body.colorFor(body.part("board"), body.board)
        }
        PartMesh {
            slotId: "cpu"
            shape: "#Cylinder"
            rest: Qt.vector3d(-6, 16, -14)
            size: Qt.vector3d(0.055, 0.04, 0.055)
            paint: body.colorFor(body.part("cpu"), body.silicon)
            metal: true
        }
        PartMesh {
            slotId: "memory"
            rest: Qt.vector3d(2, 18, -17)
            size: Qt.vector3d(0.012, 0.1, 0.008)
            paint: body.colorFor(body.part("memory"), body.memory)
        }
        PartMesh {
            slotId: "memory"
            rest: Qt.vector3d(4.2, 18, -17)
            size: Qt.vector3d(0.012, 0.1, 0.008)
            paint: body.colorFor(body.part("memory"), body.memory)
        }
        PartMesh {
            slotId: "gpu"
            rest: Qt.vector3d(2, 8, -8)
            size: Qt.vector3d(0.24, 0.035, 0.1)
            paint: body.colorFor(body.part("gpu"), theme.colors.blue)
            metal: true
        }
        PartMesh {
            slotId: "add-gpu"
            visible: body.part("add-gpu") !== null
            rest: Qt.vector3d(2, 4, 2)
            size: Qt.vector3d(0.2, 0.03, 0.08)
            paint: body.colorFor(body.part("add-gpu"), theme.colors.orange)
        }
        PartMesh {
            slotId: body.part("drive0") ? "drive0" : ""
            visible: body.part("drive0") !== null
            rest: Qt.vector3d(-12, 5, 8)
            size: Qt.vector3d(0.1, 0.025, 0.14)
            paint: body.colorFor(body.part("drive0"), body.storage)
        }
        PartMesh {
            slotId: "add-drive"
            visible: body.part("add-drive") !== null
            rest: Qt.vector3d(-12, 9, 8)
            size: Qt.vector3d(0.1, 0.025, 0.14)
            paint: body.colorFor(body.part("add-drive"), body.storage)
        }
        PartMesh {
            rest: Qt.vector3d(12, 6, 10)
            size: Qt.vector3d(0.12, 0.1, 0.14)
            paint: body.power
        }
    }
}
