import QtQuick
import QtQuick.Controls.Basic
import com.Application

Rectangle {
    id: root

    property var selectedFormula: null

    visible: false
    width: 240
    height: 300

    color: "#fafafa"
    radius: 6
    border.width: 1
    border.color: "#c8c8c8"
    clip: true

    MeActionsControl {
        id: meActionsControl
    }

    MeActionsModel {
        id: meActionsModel
    }

    function open() {
        root.visible = true
        sectionsList.model = null
        root.selectedFormula = null
        meActionsModel.update()
        sectionsList.model = meActionsModel.sections()
    }

    ListView {
        id: sectionsList

        anchors.fill: parent
        anchors.margins: 6

        spacing: 4
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        WheelHandler {
            target: null
            blocking: true

            onWheel: (event) => {
                var delta = event.pixelDelta.y !== 0
                    ? event.pixelDelta.y
                    : event.angleDelta.y

                sectionsList.contentY -= delta
                sectionsList.returnToBounds()
            }
        }

        ScrollBar.vertical: ScrollBar {
            width: 5
            policy: ScrollBar.AsNeeded
        }

        delegate: Column {
            id: sectionDelegate

            required property var modelData
            property var section: modelData

            width: sectionsList.width - 6
            spacing: 2

            Text {
                width: parent.width
                height: 24
                leftPadding: 6
                text: sectionDelegate.section.name()
                font.pixelSize: 12
                font.bold: true
                verticalAlignment: Text.AlignVCenter
                color: "#444444"
                elide: Text.ElideRight
            }

            Repeater {
                model: sectionDelegate.section.actions()

                delegate: Loader {
                    id: actionLoader

                    required property var modelData
                    property var actionData: modelData

                    width: sectionDelegate.width
                    height: item ? item.implicitHeight : 0
                    sourceComponent: {
                        switch (actionData.type()) {
                        case "simplify":
                        case "annotateTypes": return expressionAction
                        case "termElaborator": return parserAction
                        case "formula": return formulaAction
                        case "matrix": return matrixAction
                        default: return null
                        }
                    }

                    Component {
                        id: expressionAction

                        Column {
                            id: expressionItem
                            width: actionLoader.width
                            readonly property bool simplify: actionLoader.actionData.type() === "simplify"
                            readonly property var choices: simplify
                                ? meActionsModel.simplifiers() : meActionsModel.functionFiles()
                            readonly property bool direct: simplify && choices.length === 1

                            function apply(choice, button) {
                                let error = ""
                                if (simplify)
                                    error = meActionsControl.simplify(choice.functions, choice.trs)
                                else if (!meActionsControl.annotateTypes(choice))
                                    error = qsTr("Cannot type this selection with %1.").arg(choice)
                                if (error.length)
                                    button.ToolTip.show(error, 4500)
                                else
                                    root.visible = false
                            }

                            Button {
                                id: expressionButton
                                width: parent.width
                                height: 34
                                text: actionLoader.actionData.name()
                                checkable: !expressionItem.direct
                                font.pixelSize: 12
                                onClicked: {
                                    if (expressionItem.direct)
                                        expressionItem.apply(expressionItem.choices[0], this)
                                }
                                contentItem: Text {
                                    text: expressionButton.text + (expressionItem.direct ? ""
                                        : expressionButton.checked ? "  ▴" : "  ▾")
                                    font: expressionButton.font
                                    color: "#282828"
                                    verticalAlignment: Text.AlignVCenter
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }
                            Repeater {
                                model: expressionButton.checked ? expressionItem.choices : []
                                delegate: Button {
                                    required property var modelData
                                    width: actionLoader.width
                                    height: 32
                                    text: expressionItem.simplify
                                        ? modelData.trs + " (" + modelData.functions + ")" : modelData
                                    font.pixelSize: 12
                                    flat: true
                                    onClicked: expressionItem.apply(modelData, this)
                                }
                            }
                        }
                    }

                    Component {
                        id: matrixAction

                        Rectangle {
                            id: matrixItem

                            width: actionLoader.width
                            implicitHeight: 76
                            radius: 4
                            color: matrixHover.hovered ? "#eeeeee" : "transparent"

                            HoverHandler {
                                id: matrixHover
                            }

                            Column {
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 4
                                spacing: 2

                                Row {
                                    width: parent.width
                                    height: 36
                                    spacing: 6

                                    Text {
                                        width: 50
                                        height: parent.height
                                        text: qsTr("Rows")
                                        font.pixelSize: 12
                                        color: "#282828"
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    Slider {
                                        id: rowsSlider

                                        width: parent.width - 86
                                        height: parent.height
                                        from: 1
                                        to: 10
                                        stepSize: 1
                                        snapMode: Slider.SnapAlways
                                        value: actionLoader.actionData.rows()

                                        onMoved: {
                                            meActionsControl.scaleMatrix(
                                                actionLoader.actionData,
                                                Math.round(value),
                                                Math.round(columnsSlider.value))
                                        }
                                    }

                                    Text {
                                        width: 24
                                        height: parent.height
                                        text: Math.round(rowsSlider.value)
                                        font.pixelSize: 12
                                        color: "#444444"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }

                                Row {
                                    width: parent.width
                                    height: 36
                                    spacing: 6

                                    Text {
                                        width: 50
                                        height: parent.height
                                        text: qsTr("Columns")
                                        font.pixelSize: 12
                                        color: "#282828"
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    Slider {
                                        id: columnsSlider

                                        width: parent.width - 86
                                        height: parent.height
                                        from: 1
                                        to: 10
                                        stepSize: 1
                                        snapMode: Slider.SnapAlways
                                        value: actionLoader.actionData.columns()

                                        onMoved: {
                                            meActionsControl.scaleMatrix(
                                                actionLoader.actionData,
                                                Math.round(rowsSlider.value),
                                                Math.round(value))
                                        }
                                    }

                                    Text {
                                        width: 24
                                        height: parent.height
                                        text: Math.round(columnsSlider.value)
                                        font.pixelSize: 12
                                        color: "#444444"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }

                    Component {
                        id: parserAction

                        Rectangle {
                            id: actionItem

                            width: actionLoader.width
                            implicitHeight: 34
                            radius: 4
                            color: actionHover.hovered ? "#eeeeee" : "transparent"

                            HoverHandler {
                                id: actionHover
                            }

                            Row {
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 4
                                spacing: 4

                                Text {
                                    width: parent.width
                                        - parseButton.width
                                        - inverseButton.width
                                        - parent.spacing * 2
                                    height: parent.height
                                    text: actionLoader.actionData.name()
                                    font.pixelSize: 12
                                    verticalAlignment: Text.AlignVCenter
                                    color: "#282828"
                                    elide: Text.ElideRight
                                }

                                Button {
                                    id: parseButton

                                    y: (parent.height - height) / 2
                                    width: 48
                                    height: 24
                                    text: qsTr("Parse")
                                    hoverEnabled: true

                                    contentItem: Text {
                                        text: parseButton.text
                                        font.pixelSize: 11
                                        color: "#ffffff"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    background: Rectangle {
                                        radius: 3
                                        color: parseButton.down
                                            ? "#4e4e4e"
                                            : parseButton.hovered ? "#666666" : "#585858"
                                    }
                                    onClicked: {
                                        meActionsControl.parse(actionLoader.actionData.name())
                                    }
                                }

                                Button {
                                    id: inverseButton

                                    y: (parent.height - height) / 2
                                    width: 54
                                    height: 24
                                    text: qsTr("Inverse")
                                    hoverEnabled: true

                                    contentItem: Text {
                                        text: inverseButton.text
                                        font.pixelSize: 11
                                        color: "#444444"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    background: Rectangle {
                                        radius: 3
                                        color: inverseButton.down
                                            ? "#dddddd"
                                            : inverseButton.hovered ? "#f3f3f3" : "#ffffff"
                                        border.width: 1
                                        border.color: "#b8b8b8"
                                    }

                                    onClicked: {
                                        meActionsControl.parseInverse(actionLoader.actionData.name())
                                    }
                                }
                            }
                        }
                    }

                    Component {
                        id: formulaAction

                        Rectangle {
                            id: formulaItem

                            property int currentPart: actionLoader.actionData.matchedPart()
                            readonly property int partCount: actionLoader.actionData.partsNum()

                            width: actionLoader.width
                            implicitHeight: 34 + parametersColumn.implicitHeight

                            function showPart(part) {
                                const inputs = {}
                                let firstEmpty = null
                                for (let i = 0; i < fields.count; ++i) {
                                    const row = fields.itemAt(i)
                                    inputs[row.modelData.name] = row.editor.text
                                    if (!row.editor.text.trim() && !firstEmpty)
                                        firstEmpty = row.editor
                                }
                                const error = meActionsControl.applyFormula(actionLoader.actionData, part, inputs)
                                if (error.length) {
                                    if (firstEmpty)
                                        firstEmpty.forceActiveFocus()
                                    formulaItem.ToolTip.show(error, 3500)
                                    return
                                }
                                formulaItem.ToolTip.hide()
                                root.selectedFormula = actionLoader.actionData
                                currentPart = part
                            }

                            function step(delta) {
                                showPart((currentPart - 1 + delta + partCount) % partCount + 1)
                            }

                            radius: 4
                            color: root.selectedFormula === actionLoader.actionData
                                ? "#cfe3ff"
                                : formulaHover.hovered ? "#eeeeee" : "transparent"

                            HoverHandler {
                                id: formulaHover
                            }

                            Row {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: 34
                                anchors.leftMargin: 7
                                anchors.rightMargin: 4
                                spacing: 4

                                Button {
                                    id: formulaNameButton

                                    width: parent.width
                                        - previousPartButton.width
                                        - partCounter.width
                                        - nextPartButton.width
                                        - parent.spacing * 3
                                    height: parent.height
                                    text: actionLoader.actionData.name()

                                    contentItem: Text {
                                        text: formulaNameButton.text
                                        font.pixelSize: 12
                                        color: "#282828"
                                        horizontalAlignment: Text.AlignLeft
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }

                                    background: Item {}

                                    onClicked: formulaItem.step(1)
                                }

                                Button {
                                    id: previousPartButton

                                    y: (parent.height - height) / 2
                                    width: 24
                                    height: 24
                                    text: "\u25c0"

                                    onClicked: formulaItem.step(-1)
                                }

                                Text {
                                    id: partCounter

                                    width: 28
                                    height: parent.height
                                    text: formulaItem.currentPart + "/" + formulaItem.partCount
                                    font.pixelSize: 11
                                    color: "#444444"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }

                                Button {
                                    id: nextPartButton

                                    y: (parent.height - height) / 2
                                    width: 24
                                    height: 24
                                    text: "\u25b6"

                                    onClicked: formulaItem.step(1)
                                }
                            }

                            Column {
                                id: parametersColumn
                                y: 34
                                x: 7
                                width: parent.width - 14

                                Repeater {
                                    id: fields
                                    model: actionLoader.actionData.parameters()
                                    delegate: Row {
                                        required property var modelData
                                        property alias editor: input
                                        width: parametersColumn.width
                                        height: 34
                                        spacing: 6

                                        Text {
                                            id: label
                                            text: modelData.name + " : " + modelData.type
                                            width: Math.min(implicitWidth, parent.width * 0.48)
                                            height: input.height
                                            verticalAlignment: Text.AlignVCenter
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                        TextField {
                                            id: input
                                            width: parent.width - label.width - parent.spacing
                                            height: 30
                                            placeholderText: qsTr("Expression")
                                            font.pixelSize: 12
                                            selectByMouse: true
                                            onAccepted: formulaItem.step(1)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#e4e4e4"
            }
        }
    }
}
