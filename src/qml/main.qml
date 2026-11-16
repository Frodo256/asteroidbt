import QtQuick 2.9
import org.asteroid.controls 1.0
import org.asteroid.utils 1.0
import org.asteroid.btctl 1.0

Application {
    id: app

    centerColor: "#0b2239"
    outerColor: "#02060d"

    property string forgetPath: ""
    property string forgetName: ""
    property bool showForgetDialog: false

    BluetoothManager { id: bt }

    Component.onDestruction: bt.shutdown()

    Connections {
        target: bt
        onPoweredChanged: {
            if (bt.powered && bt.available && !bt.discovering)
                bt.startDiscovery()
        }
    }

    PageHeader {
        id: header
        text: qsTr("Bluetooth")
    }

    Item {
        id: statusRow
        anchors {
            top: header.bottom
            left: parent.left
            right: parent.right
        }
        height: Dims.h(13)

        Rectangle {
            anchors.fill: parent
            color: "#22000000"
        }

        Icon {
            id: powerIcon
            name: bt.powered ? "ios-bluetooth" : "ios-bluetooth-off-outline"
            width: Dims.l(9)
            height: width
            anchors {
                left: parent.left
                leftMargin: Dims.w(16)
                verticalCenter: parent.verticalCenter
            }
            color: bt.powered ? "#4fc3f7" : "#90a4ae"
        }

        Column {
            anchors {
                left: powerIcon.right
                leftMargin: Dims.l(3)
                right: scanButton.left
                rightMargin: Dims.l(2)
                verticalCenter: parent.verticalCenter
            }
            spacing: Dims.l(0.6)

            Label {
                width: parent.width
                text: !bt.available ? qsTr("Bluetooth unavailable")
                                   : bt.powered ? qsTr("Bluetooth on")
                                                : qsTr("Bluetooth off")
                font.pixelSize: Dims.l(5.5)
                maximumLineCount: 1
                elide: Text.ElideRight
            }

            Label {
                width: parent.width
                text: !bt.available ? qsTr("Waiting for the Bluetooth service")
                                   : !bt.powered ? qsTr("Enable Bluetooth in Settings")
                                                 : bt.discovering ? qsTr("Scanning for devices...")
                                                                  : qsTr("Tap search to scan")
                font.pixelSize: Dims.l(3.8)
                color: "#b0bec5"
                maximumLineCount: 1
                elide: Text.ElideRight
            }
        }

        IconButton {
            id: scanButton
            width: Dims.l(11)
            height: width
            anchors {
                right: parent.right
                rightMargin: Dims.w(12)
                verticalCenter: parent.verticalCenter
            }
            iconName: bt.discovering ? "ios-close" : "ios-search"
            iconColor: bt.powered ? "#4fc3f7" : "#607d8b"
            enabled: bt.powered && bt.available && !bt.operationBusy
            opacity: enabled ? 1.0 : 0.35
            onClicked: bt.discovering ? bt.stopDiscovery() : bt.startDiscovery()
        }
    }

    ListView {
        id: deviceList
        model: bt
        anchors {
            top: statusRow.bottom
            bottom: parent.bottom
            horizontalCenter: parent.horizontalCenter
            topMargin: Dims.h(1)
            bottomMargin: Dims.h(8)
        }
        width: Dims.w(88)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        visible: bt.powered && bt.count > 0

        delegate: DeviceRow {
            width: deviceList.width
            height: Dims.h(16)
            deviceName: model.name
            address: model.address
            status: model.status
            connected: model.connected
            paired: model.paired
            busy: model.busy
            iconName: model.icon
            enabled: !bt.operationBusy
            onTapped: bt.toggleDevice(index)
            onForgetRequested: {
                if (!model.paired)
                    return
                app.forgetPath = model.path
                app.forgetName = model.name.length > 0 ? model.name : model.address
                app.showForgetDialog = true
            }
        }
    }

    Item {
        id: emptyState
        anchors {
            top: statusRow.bottom
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        visible: !bt.available || !bt.powered || bt.count === 0

        Column {
            width: Dims.w(72)
            anchors.centerIn: parent
            spacing: Dims.l(2)

            Icon {
                width: Dims.l(15)
                height: width
                anchors.horizontalCenter: parent.horizontalCenter
                name: bt.discovering ? "ios-sync" : "ios-bluetooth-outline"
                color: bt.powered ? "#4fc3f7" : "#90a4ae"
                RotationAnimation on rotation {
                    from: 0
                    to: 360
                    duration: 1200
                    loops: Animation.Infinite
                    running: bt.discovering
                }
            }

            Label {
                width: parent.width
                text: !bt.available ? qsTr("Bluetooth service is not running")
                                   : !bt.powered ? qsTr("Bluetooth is off")
                                                 : bt.discovering ? qsTr("Scanning for devices...")
                                                                  : qsTr("No devices found")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: Dims.l(5.5)
            }

            Label {
                width: parent.width
                text: !bt.available ? qsTr("Start the Bluetooth service and reopen the app")
                                   : !bt.powered ? qsTr("Enable Bluetooth in Settings, then reopen the app")
                                                 : bt.discovering ? qsTr("Keep nearby devices discoverable")
                                                                  : qsTr("Tap the search icon to scan again")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: Dims.l(3.8)
                color: "#90a4ae"
            }
        }
    }

    Rectangle {
        id: errorBanner
        z: 100
        width: Dims.w(78)
        height: errorLabel.implicitHeight + Dims.l(3)
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: Dims.h(7)
        }
        color: "#cc8b0000"
        radius: Dims.l(2)
        visible: bt.errorString.length > 0

        Label {
            id: errorLabel
            anchors {
                fill: parent
                margins: Dims.l(1.5)
            }
            text: bt.errorString
            font.pixelSize: Dims.l(3.8)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }

        MouseArea {
            anchors.fill: parent
            onClicked: bt.clearError()
        }
    }

    Item {
        id: forgetDialog
        anchors.fill: parent
        z: 200
        visible: app.showForgetDialog

        Rectangle {
            anchors.fill: parent
            color: "#cc000000"

            MouseArea {
                anchors.fill: parent
                onClicked: app.showForgetDialog = false
            }
        }

        Rectangle {
            id: forgetBox
            width: Dims.w(94)
            height: forgetColumn.implicitHeight + Dims.h(7)
            anchors.centerIn: parent
            radius: Dims.l(4)
            color: "#1b2a38"
            border.color: "#3a5268"
            border.width: Dims.l(0.5)

            Column {
                id: forgetColumn
                anchors {
                    top: parent.top
                    left: parent.left
                    right: parent.right
                    topMargin: Dims.h(3.5)
                    leftMargin: Dims.w(2)
                    rightMargin: Dims.w(2)
                }
                spacing: Dims.h(1.2)

                Label {
                    width: parent.width
                    text: qsTr("Forget device?")
                    font.pixelSize: Dims.l(6)
                    horizontalAlignment: Text.AlignHCenter
                }

                Label {
                    width: parent.width
                    text: app.forgetName
                    font.pixelSize: Dims.l(4.4)
                    color: "#b0bec5"
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    wrapMode: Text.WordWrap
                }

                Item {
                    width: 1
                    height: Dims.h(0.8)
                }

                Row {
                    width: parent.width
                    spacing: Dims.w(2)

                    Rectangle {
                        width: (parent.width - parent.spacing) / 2
                        height: Dims.h(13)
                        radius: Dims.l(3)
                        color: cancelArea.pressed ? "#2f4358" : "#24384b"

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Cancel")
                            font.pixelSize: Dims.l(5.5)
                        }

                        MouseArea {
                            id: cancelArea
                            anchors.fill: parent
                            onClicked: app.showForgetDialog = false
                        }
                    }

                    Rectangle {
                        width: (parent.width - parent.spacing) / 2
                        height: Dims.h(13)
                        radius: Dims.l(3)
                        color: forgetArea.pressed ? "#c62828" : "#8b0000"

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("OK")
                            font.pixelSize: Dims.l(5.5)
                        }

                        MouseArea {
                            id: forgetArea
                            anchors.fill: parent
                            onClicked: {
                                app.showForgetDialog = false
                                bt.forgetDevice(app.forgetPath)
                            }
                        }
                    }
                }
            }
        }
    }
}
