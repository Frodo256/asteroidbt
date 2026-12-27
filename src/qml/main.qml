import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.btctl 1.0

Application {
    id: app

    // Plain black background instead of the animated Asteroid mesh colors.
    centerColor: "black"
    outerColor: "black"

    property string dialogPath: ""
    property string dialogName: ""
    property string dialogAlias: ""
    property string dialogAddress: ""
    property bool dialogPaired: false
    property bool dialogBonded: false
    property bool dialogTrusted: false
    property bool showDeviceDialog: false

    BluetoothManager { id: bt }

    Component.onDestruction: bt.shutdown()

    // Disable the mesh animation itself, not merely hide it with black colors.
    Component.onCompleted: {
        for (var i = 0; i < app.children.length; ++i) {
            var child = app.children[i]
            if (child && child.animated !== undefined)
                child.animated = false
        }
    }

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

    Component {
        id: scanFooter

        Item {
            width: deviceList.width
            height: Dims.h(18)
            visible: bt.powered && bt.available && !bt.discovering

            IconButton {
                id: scanAgainButton
                width: Dims.l(13)
                height: width
                anchors.centerIn: parent
                iconName: "ios-search"
                iconColor: "#4fc3f7"
                enabled: !bt.operationBusy
                opacity: enabled ? 1.0 : 0.35
                onClicked: bt.startDiscovery()
            }
        }
    }

    ListView {
        id: deviceList
        model: bt
        anchors {
            top: header.bottom
            bottom: parent.bottom
            horizontalCenter: parent.horizontalCenter
            topMargin: Dims.h(1)
            bottomMargin: Dims.h(8)
        }
        width: Dims.w(88)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        visible: bt.powered && bt.count > 0
        footer: scanFooter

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
                app.dialogPath = model.path
                app.dialogName = model.bluezName
                app.dialogAlias = model.alias
                app.dialogAddress = model.address
                app.dialogPaired = model.paired
                app.dialogBonded = model.bonded
                app.dialogTrusted = model.trusted
                app.showDeviceDialog = true
            }
        }
    }

    Item {
        id: emptyState
        anchors {
            top: header.bottom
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
                                                                  : qsTr("Tap scan to search again")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: Dims.l(3.8)
                color: "#90a4ae"
            }

            IconButton {
                width: Dims.l(13)
                height: width
                anchors.horizontalCenter: parent.horizontalCenter
                iconName: "ios-search"
                iconColor: "#4fc3f7"
                visible: bt.powered && bt.available && !bt.discovering
                enabled: !bt.operationBusy
                opacity: enabled ? 1.0 : 0.35
                onClicked: bt.startDiscovery()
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
        id: deviceDialog
        anchors.fill: parent
        z: 200
        visible: app.showDeviceDialog

        Rectangle {
            anchors.fill: parent
            color: "#cc000000"

            MouseArea {
                anchors.fill: parent
                onClicked: app.showDeviceDialog = false
            }
        }

        Rectangle {
            id: deviceBox
            width: Dims.w(94)
            height: Math.min(dialogColumn.implicitHeight + Dims.h(6), Dims.h(88))
            anchors.centerIn: parent
            radius: Dims.l(4)
            color: "#1b2a38"
            border.color: "#3a5268"
            border.width: Dims.l(0.5)

            Flickable {
                id: dialogFlick
                anchors {
                    fill: parent
                    margins: Dims.w(2)
                    topMargin: Dims.h(3)
                    bottomMargin: Dims.h(3)
                }
                contentWidth: width
                contentHeight: dialogColumn.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: dialogColumn
                    width: dialogFlick.width
                    spacing: Dims.h(0.15)

                    Label {
                        width: parent.width
                        text: qsTr("Name: ") + (app.dialogName.length > 0 ? app.dialogName : qsTr("Unknown"))
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        width: parent.width
                        text: qsTr("Alias: ") + (app.dialogAlias.length > 0 ? app.dialogAlias : qsTr("Unknown"))
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        width: parent.width
                        text: qsTr("MAC: ") + (app.dialogAddress.length > 0 ? app.dialogAddress : qsTr("Unknown"))
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                    }

                    Label {
                        width: parent.width
                        text: qsTr("Paired: ") + (app.dialogPaired ? "true" : "false")
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Label {
                        width: parent.width
                        text: qsTr("Bonded: ") + (app.dialogBonded ? "true" : "false")
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Label {
                        width: parent.width
                        text: qsTr("Trusted: ") + (app.dialogTrusted ? "true" : "false")
                        font.pixelSize: Dims.l(4.0)
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Item {
                        width: 1
                        height: Dims.h(0.2)
                    }

                    Row {
                        width: parent.width
                        spacing: Dims.w(2)
                        visible: app.dialogPaired

                        Rectangle {
                            width: (parent.width - parent.spacing) / 2
                            height: Dims.h(12)
                            radius: Dims.l(3)
                            color: forgetActionArea.pressed ? "#c62828" : "#8b0000"

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Forget")
                                font.pixelSize: Dims.l(5.2)
                            }

                            MouseArea {
                                id: forgetActionArea
                                anchors.fill: parent
                                onClicked: {
                                    app.showDeviceDialog = false
                                    bt.forgetDevice(app.dialogPath)
                                }
                            }
                        }

                        Rectangle {
                            width: (parent.width - parent.spacing) / 2
                            height: Dims.h(12)
                            radius: Dims.l(3)
                            color: closePairedArea.pressed ? "#2f4358" : "#24384b"

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Close")
                                font.pixelSize: Dims.l(5.2)
                            }

                            MouseArea {
                                id: closePairedArea
                                anchors.fill: parent
                                onClicked: app.showDeviceDialog = false
                            }
                        }
                    }

                    Row {
                        width: parent.width
                        spacing: Dims.w(2)
                        visible: !app.dialogPaired

                        Rectangle {
                            width: (parent.width - parent.spacing) / 2
                            height: Dims.h(12)
                            radius: Dims.l(3)
                            color: pairActionArea.pressed ? "#1565c0" : "#0d47a1"

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Pair")
                                font.pixelSize: Dims.l(5.2)
                            }

                            MouseArea {
                                id: pairActionArea
                                anchors.fill: parent
                                enabled: !bt.operationBusy
                                onClicked: {
                                    app.showDeviceDialog = false
                                    bt.pairDevice(app.dialogPath)
                                }
                            }
                        }

                        Rectangle {
                            width: (parent.width - parent.spacing) / 2
                            height: Dims.h(12)
                            radius: Dims.l(3)
                            color: closeUnpairedArea.pressed ? "#2f4358" : "#24384b"

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Close")
                                font.pixelSize: Dims.l(5.2)
                            }

                            MouseArea {
                                id: closeUnpairedArea
                                anchors.fill: parent
                                onClicked: app.showDeviceDialog = false
                            }
                        }
                    }
                }
            }
        }
    }
}
