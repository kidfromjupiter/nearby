import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: card
    required property list<string> texts
    required property string sender
    property int currentIndex: 0
    readonly property string currentText: texts[currentIndex] ?? ""
    signal returnHomeRequested()

    radius: 24
    color: "white"
    border.color: "#BCE5F5"
    onCurrentIndexChanged: {
        copied.stop()
        body.cursorPosition = 0
        scroll.contentItem.contentY = 0
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12

        Label {
            text: qsTr("Received")
            color: "#06384C"
            font.pointSize: 18
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("From %1").arg(card.sender)
            textFormat: Text.PlainText
            color: "#57707A"
            elide: Text.ElideRight
        }
        RowLayout {
            visible: card.texts.length > 1
            Layout.fillWidth: true
            Button {
                text: qsTr("Previous")
                enabled: card.currentIndex > 0
                onClicked: --card.currentIndex
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("%1 of %2").arg(card.currentIndex + 1).arg(card.texts.length)
                color: "#377B95"
            }
            Button {
                objectName: "nextText"
                text: qsTr("Next")
                enabled: card.currentIndex + 1 < card.texts.length
                onClicked: ++card.currentIndex
            }
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            clip: true
            contentWidth: availableWidth
            background: Rectangle {
                radius: 12
                color: "#F2FAFD"
                border.color: body.activeFocus ? "#0D6D90" : "#BCE5F5"
            }
            TextArea {
                id: body
                objectName: "receivedText"
                text: card.currentText
                textFormat: TextEdit.PlainText
                readOnly: true
                Component.onCompleted: cursorPosition = 0
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                padding: 12
                color: "#1A1C1E"
                background: null
            }
        }
        GridLayout {
            Layout.fillWidth: true
            columnSpacing: 10
            rowSpacing: 8
            columns: width >= homeButton.implicitWidth + copyButton.implicitWidth + columnSpacing ? 2 : 1
            IncomingActionButton {
                id: homeButton
                normalColor: "#6EA7B6"
                text: qsTr("Go back home")
                onClicked: card.returnHomeRequested()
            }
            IncomingActionButton {
                id: copyButton
                objectName: "copyText"
                text: copied.running ? qsTr("Copied!") : qsTr("Copy")
                onClicked: {
                    appController.copyText(card.currentText)
                    copied.restart()
                }
                Timer {
                    id: copied
                    interval: 2000
                }
            }
        }
    }
}
