import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: action
    property color normalColor: "#06384C"
    property color hoverColor: "#195871"
    Layout.fillWidth: true

    contentItem: Text {
        text: action.text
        font.pointSize: 14
        font.weight: 600
        color: "white"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        implicitHeight: 46
        radius: 12
        color: action.hovered ? action.hoverColor : action.normalColor
        border.color: "#91C8DE"
        border.width: 1
    }
}
