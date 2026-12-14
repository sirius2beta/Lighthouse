import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import DeNovoViewer.Display 1.0
import DeNovoViewer 1.0

Item {
    id: root
    width: 300
    height: 350
    signal homePage()

    Rectangle {
        anchors.fill: parent
        color: "#1a1a1c"
        border.color: "#565656"

        Rectangle {
            id: titleBar
            height: 40
            color: "#333333"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top

            Text {
                color: "#ffffff"
                text: qsTr("Mav Control") // 若需維持原標題可改回 Winch Control
                anchors.fill: parent
                font.pixelSize: 18
                verticalAlignment: Text.AlignVCenter
                anchors.rightMargin: 10
                anchors.leftMargin: 10
                font.family: Constants.font.family
            }

            DNButton {
                text: "home"
                anchors.right: parent.right
                height: 40
                onClicked: {
                    root.parent.source = ""
                }
            }
        }

        // Grid Layout 區域
        GridLayout {
            id: controlGrid
            anchors.top: titleBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 16

            columns: 2
            columnSpacing: 5
            rowSpacing: 5

            // 共用按鈕樣式元件
            component ModeButton: Button {
                id: btn
                property color baseColor: "#464543"
                property color pressedColor: "#5e5d5a"

                Layout.fillWidth: true
                Layout.fillHeight: true

                topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    padding: 0

                contentItem: Text {
                    text: btn.text
                    color: "#ffffff"
                    font.pixelSize: 16
                    font.family: Constants.font.family
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    radius: 10
                    color: btn.pressed ? btn.pressedColor : btn.baseColor
                    border.color: "#dcdcdc"
                    border.width: 1
                }
            }

            // 第 1 列：Arm / Disarm
            ModeButton {
                id: btnArm
                text: qsTr("Arm")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.arm()
                }
            }

            ModeButton {
                id: btnDisarm
                text: qsTr("Disarm")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.disarm()
                }
            }

            // 第 2 列：Manual / Hold
            ModeButton {
                id: btnManual
                text: qsTr("Manual")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.manualMode()
                }
            }

            ModeButton {
                id: btnHold
                text: qsTr("Hold")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.holdMode()
                }
            }

            // 第 3 列：Auto / Loiter
            ModeButton {
                id: btnAuto
                text: qsTr("Auto")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.autoMode()
                }
            }

            ModeButton {
                id: btnLoiter
                text: qsTr("Loiter")
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.loiterMode()
                }
            }

            // 第 4 列：RTL（左欄，深紅色警示底色，右欄自動留白）
            ModeButton {
                id: btnRtl
                text: qsTr("RTL")
                baseColor: "#8c230f"
                pressedColor: "#a82d16"
                onClicked: {
                    if (DeNovoViewer.boatManager.activeBoat)
                        DeNovoViewer.boatManager.activeBoat.rtlMode()
                }
            }
        }
    }
}
