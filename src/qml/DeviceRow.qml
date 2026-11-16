import QtQuick 2.9
import org.asteroid.controls 1.0

Item {
    id: row

    property string deviceName
    property string address
    property string status
    property bool connected: false
    property bool paired: false
    property bool busy: false
    property string iconName

    signal tapped()
    signal forgetRequested()

    width: parent.width
    height: Dims.h(16)
    opacity: enabled ? 1.0 : 0.55

    property bool longPressTriggered: false

    Timer {
        id: longPressTimer
        interval: 2000
        repeat: false
        onTriggered: {
            row.longPressTriggered = true
            row.forgetRequested()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: pressArea.pressed ? "#26ffffff" : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    MouseArea {
        id: pressArea
        anchors.fill: parent
        enabled: row.enabled && !row.busy
        onPressed: {
            row.longPressTriggered = false
            if (row.paired)
                longPressTimer.restart()
        }
        onReleased: longPressTimer.stop()
        onCanceled: {
            longPressTimer.stop()
            row.longPressTriggered = false
        }
        onClicked: {
            if (row.longPressTriggered) {
                row.longPressTriggered = false
                return
            }
            row.tapped()
        }
    }

    Icon {
        id: deviceIcon
        name: row.iconName.length > 0 ? row.iconName : "ios-bluetooth-outline"
        width: Dims.l(9)
        height: width
        anchors {
            left: parent.left
            leftMargin: Dims.w(8)
            verticalCenter: parent.verticalCenter
        }
        color: row.connected ? "#4fc3f7" : "#eceff1"
        opacity: row.busy ? 0.5 : 1.0
    }

    Column {
        anchors {
            left: deviceIcon.right
            leftMargin: Dims.l(3)
            right: rightState.left
            rightMargin: Dims.l(2)
            verticalCenter: parent.verticalCenter
        }
        spacing: Dims.l(0.7)

        Label {
            width: parent.width
            text: row.deviceName.length > 0 ? row.deviceName : row.address
            font.pixelSize: Dims.l(5.8)
            font.styleName: "SemiCondensed Light"
            maximumLineCount: 1
            elide: Text.ElideRight
        }

        Label {
            width: parent.width
            text: row.busy || row.connected || row.paired
                  ? row.status
                  : (row.deviceName.length > 0 && row.deviceName !== row.address
                     ? row.address
                     : row.status)
            font.pixelSize: Dims.l(3.8)
            color: row.connected ? "#81d4fa" : "#90a4ae"
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }

    Item {
        id: rightState
        width: Dims.l(8)
        height: width
        anchors {
            right: parent.right
            rightMargin: Dims.w(4)
            verticalCenter: parent.verticalCenter
        }

        Icon {
            anchors.fill: parent
            name: "ios-checkmark-circle"
            color: "#4fc3f7"
            visible: row.connected && !row.busy
        }

        Icon {
            id: busyIcon
            anchors.fill: parent
            name: "ios-sync"
            color: "#4fc3f7"
            visible: row.busy
            RotationAnimation on rotation {
                from: 0
                to: 360
                duration: 900
                loops: Animation.Infinite
                running: row.busy
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: Dims.l(3)
            height: width
            radius: width / 2
            color: "#90a4ae"
            visible: row.paired && !row.connected && !row.busy
        }
    }
}
