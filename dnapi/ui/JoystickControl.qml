import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import DeNovoViewer.Display 1.0
import DeNovoViewer 1.0

Item {
    id: root
    width: 620
    height: 520

    // MANUAL_CONTROL axes use signed values in the range -1000..1000.
    // Throttle holds its position; rudder springs back to center on release.
    property int throttle: 0
    property int rudder: 0

    onThrottleChanged: DeNovoViewer.joystickControlManager.setAxes(throttle, rudder)
    onRudderChanged: DeNovoViewer.joystickControlManager.setAxes(throttle, rudder)

    function clampAxis(value) {
        var axisValue = Math.max(-1000, Math.min(1000, Math.round(value)))
        return Math.abs(axisValue) <= 5 ? 0 : axisValue
    }

    Rectangle {
        anchors.fill: parent
        color: "#1a1a1c"
        border.color: "#565656"

        // Consume clicks in the empty panel area so they do not reach controls below.
        MouseArea {
            anchors.fill: parent
            onClicked: function(mouse) { mouse.accepted = true }
        }

        Button {
            id: manualControlToggle
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: 4
            width: 82
            height: 30
            checkable: true
            checked: DeNovoViewer.joystickControlManager.enabled
            text: checked ? qsTr("Enabled") : qsTr("Disabled")
            font.pixelSize: 11
            onToggled: DeNovoViewer.joystickControlManager.setEnabled(checked)
        }

        Row {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 24

            Item {
                id: throttleControl
                width: (parent.width - parent.spacing) / 2
                height: parent.height

                Text {
                    anchors.top: parent.top
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Math.round(root.throttle / 10) + "%"
                    color: "white"
                    font.pixelSize: 24
                    font.bold: true
                }
                Rectangle {
                    id: throttleTrack
                    width: Math.min(104, throttleControl.width * 0.5)
                    height: throttleControl.height - 125
                    anchors.top: parent.top
                    anchors.topMargin: 42
                    anchors.horizontalCenter: parent.horizontalCenter
                    radius: width / 2
                    color: "transparent"
                    border.color: "#f3f3f3"
                    border.width: 2

                    Rectangle { width: parent.width + 56; height: 1; color: "#dddddd"; anchors.centerIn: parent }
                    Rectangle {
                        id: throttleKnob
                        width: Math.min(78, parent.width - 12)
                        height: width
                        radius: width / 2
                        color: "white"
                        border.color: "#17445b"
                        border.width: 1
                        x: (parent.width - width) / 2
                        y: (parent.height - height) * (1 - (root.throttle + 1000) / 2000)
                    }
                    MouseArea {
                        anchors.fill: parent
                        onPressed: function(mouse) { setThrottle(mouse.y) }
                        onPositionChanged: function(mouse) { if (pressed) setThrottle(mouse.y) }
                        onReleased: { if (Math.abs(root.throttle) <= 50) root.throttle = 0 }
                        function setThrottle(y) {
                            var pos = Math.max(0, Math.min(height, y)) / height
                            root.throttle = root.clampAxis(1000 - pos * 2000)
                        }
                    }
                }
                Rectangle {
                    width: 120; height: 48
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "transparent"; border.color: "#dddddd"
                    Text { anchors.centerIn: parent; color: "white"; text: root.throttle; font.pixelSize: 20 }
                }
            }

            Item {
                id: rudderControl
                width: (parent.width - parent.spacing) / 2
                height: parent.height

                Text { text: "L"; color: "white"; font.pixelSize: 22; font.bold: true; anchors.left: parent.left; anchors.leftMargin: 28; anchors.top: parent.top; anchors.topMargin: 76 }
                Text { text: "R"; color: "white"; font.pixelSize: 22; font.bold: true; anchors.right: parent.right; anchors.rightMargin: 28; anchors.top: parent.top; anchors.topMargin: 76 }
                Rectangle {
                    id: rudderTrack
                    width: rudderControl.width - 16
                    height: Math.min(72, rudderControl.height * 0.18)
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -12
                    radius: height / 2
                    color: "transparent"
                    border.color: "#f3f3f3"
                    border.width: 2
                    Rectangle { width: 1; height: parent.height + 50; color: "#dddddd"; anchors.centerIn: parent }
                    Rectangle {
                        id: rudderKnob
                        width: Math.min(78, parent.height - 12)
                        height: width
                        radius: width / 2
                        color: "white"
                        border.color: "#17445b"
                        border.width: 1
                        x: (parent.width - width) / 2 + root.rudder / 1000 * (parent.width - width) / 2
                        y: (parent.height - height) / 2
                    }
                    MouseArea {
                        anchors.fill: parent
                        onPressed: function(mouse) { setRudder(mouse.x) }
                        onPositionChanged: function(mouse) { if (pressed) setRudder(mouse.x) }
                        onReleased: root.rudder = 0
                        function setRudder(x) {
                            var pos = Math.max(0, Math.min(width, x)) / width
                            root.rudder = root.clampAxis((pos * 2 - 1) * 1000)
                        }
                    }
                }
                Rectangle {
                    width: 120; height: 48
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "transparent"; border.color: "#dddddd"
                    Text { anchors.centerIn: parent; color: "white"; text: root.rudder; font.pixelSize: 20 }
                }
            }
        }
    }
}

