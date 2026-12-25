import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: root

    width: 680
    height: 470

    color: "#947fa0"
    radius: 6

    Button {
        id: closeButton

        width: 40
        height: 32

        anchors {
            top: parent.top
            right: parent.right
        }

        text: "×"

        onClicked: root.Window.window.close()
    }

    Column {
        anchors.fill: parent
        anchors.margins: 30
        spacing: 14

        Text {
            text: "Try Algebra"
            color: "#e7f2ff"
            font.pixelSize: 25
        }

        RowLayout {
            width: parent.width

            Text {
                text: "Select project"
                color: "white"
                font.pixelSize: 21

                Layout.fillWidth: true
            }

            Button {
                text: "Open folder"

                onClicked: {
                    folderDialog.open()
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 275

            color: "#a49bb2"

            ListView {
                id: projectList

                anchors {
                    fill: parent
                    margins: 12
                }

                model: UserApplication.applicationModel().recentFolders
                spacing: 2
                clip: true

                delegate: Rectangle {
                    id: projectRow
                    required property string modelData

                    width: projectList.width
                    height: Math.max(32, removeButton.implicitHeight)

                    color: {
                        if (mouseArea.containsMouse)
                            return "#eeeeee"

                        return "#dddddd"
                    }

                    border.color: "#cccccc"

                    Text {
                        anchors {
                            left: parent.left
                            leftMargin: 7
                            right: removeButton.left
                            rightMargin: 7
                            verticalCenter: parent.verticalCenter
                        }

                        text: projectRow.modelData
                        elide: Text.ElideMiddle
                        color: "#222222"
                        font.pixelSize: 16
                    }

                    MouseArea {
                        id: mouseArea

                        anchors {
                            left: parent.left
                            right: removeButton.left
                            top: parent.top
                            bottom: parent.bottom
                        }
                        hoverEnabled: true

                        onClicked: {
                            UserApplication.projectSelected(projectRow.modelData)
                            root.Window.window.close()
                        }
                    }

                    Button {
                        id: removeButton
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Remove")
                        Accessible.name: qsTr("Remove %1 from recent projects").arg(projectRow.modelData)
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Remove from recent projects. Files stay on disk.")

                        onClicked: UserApplication.applicationModel().removeRecentFolder(projectRow.modelData)
                    }
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog

        title: "Select project folder"

        onAccepted: {
            UserApplication.projectSelectedByUrl(selectedFolder)
            root.Window.window.close()
        }
    }
}
