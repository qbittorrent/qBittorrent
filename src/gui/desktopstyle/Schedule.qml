// SPDX-FileCopyrightText: 2026 wywywywycloud
// SPDX-License-Identifier: GPL-3.0-only
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root

    property bool dark: false
    property bool rightToLeft: Qt.locale().textDirection === Qt.RightToLeft
    property color surface: "transparent"
    property string title
    property string fromLabel
    property string toLabel
    property string whenLabel
    property list<string> days
    property bool scheduled: false
    property int startMinutes
    property int endMinutes
    property int dayIndex: 0

    readonly property color secondaryInk: dark ? "#a3a9b0" : "#6a7078"

    color: surface.a > 0 ? surface : (dark ? "#202124" : "#ffffff")
    implicitWidth: 480
    // Reserve the inline error row so editing never resizes the scroll area.
    implicitHeight: layout.implicitHeight + 12 + errorHint.implicitHeight
    Material.theme: dark ? Material.Dark : Material.Light
    Material.accent: dark ? "#9dcaff" : "#135fa9"
    LayoutMirroring.enabled: rightToLeft
    LayoutMirroring.childrenInherit: true

    component FieldLabel: Label {
        color: enabled ? root.Material.foreground : root.secondaryInk
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
    }

    // Keep the Material focus treatment, strengthening only the idle outline.
    component FieldOutline: Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: root.dark ? "#9299a3" : "#7c838c"
        radius: 4
    }

    component ClockField: TextField {
        id: clock
        property int minutes
        signal edited(int value)

        function format(value: int): string {
            return String(Math.floor(value / 60)).padStart(2, "0")
                + ":" + String(value % 60).padStart(2, "0")
        }

        function digit(character: string): int {
            // The input mask also accepts Arabic-Indic and Eastern Arabic-Indic digits.
            const code = character.charCodeAt(0)
            for (const zero of [0x30, 0x660, 0x6f0]) {
                if (code >= zero && code < zero + 10)
                    return code - zero
            }
            return -1
        }

        function parsedTime(): int {
            if (text.length !== 5 || text[2] !== ":")
                return -1
            const digits = [digit(text[0]), digit(text[1]), digit(text[3]), digit(text[4])]
            if (digits.includes(-1))
                return -1
            const hour = digits[0] * 10 + digits[1]
            const minute = digits[2] * 10 + digits[3]
            return hour < 24 && minute < 60 ? hour * 60 + minute : -1
        }

        function commit() {
            const value = parsedTime()
            if (value >= 0)
                edited(value)
        }

        function step(direction: int) {
            const position = cursorPosition
            const delta = position <= 2 ? 60 : 1
            commit()
            edited((minutes + 1440 + direction * delta) % 1440)
            text = Qt.binding(() => format(minutes))
            cursorPosition = position
        }

        Layout.fillWidth: true
        Layout.minimumWidth: Math.max(86, metrics.advanceWidth("00:00") + 36)
        Layout.preferredWidth: Layout.minimumWidth
        color: enabled ? root.Material.foreground : root.secondaryInk
        selectionColor: root.Material.accent
        selectedTextColor: root.dark ? "#10263d" : "#ffffff"
        horizontalAlignment: TextInput.AlignHCenter
        FieldOutline { visible: clock.enabled && !clock.activeFocus && !clock.hovered }
        inputMask: "99:99;_"
        inputMethodHints: Qt.ImhTime
        selectByMouse: true
        text: format(minutes)
        // A mask can still show the previous minute while the hour is being typed.
        // Never save that intermediate value if the rest of the input is invalid.
        readonly property bool invalid: activeFocus && parsedTime() < 0
        Accessible.description: invalid ? errorHint.text : ""
        onTextEdited: {
            if (cursorPosition === 5)
                commit()
        }
        onAccepted: commit()
        onActiveFocusChanged: {
            if (!activeFocus) {
                commit()
                text = Qt.binding(() => format(minutes))
            }
        }
        Keys.onUpPressed: step(1)
        Keys.onDownPressed: step(-1)
        FontMetrics { id: metrics; font: clock.font }
    }

    ColumnLayout {
        id: layout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 2
        spacing: 6

        Switch {
            id: toggle
            objectName: "scheduleToggle"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Accessible.name: root.title
            text: root.title
            checked: root.scheduled
            onToggled: root.scheduled = checked
            Rectangle {
                objectName: "toggleFocus"
                anchors.fill: parent
                visible: toggle.visualFocus
                color: "transparent"
                border.color: root.Material.accent
                border.width: 2
                radius: 6
            }
            contentItem: Label {
                leftPadding: toggle.mirrored ? 0 : toggle.indicator.width + toggle.spacing
                rightPadding: toggle.mirrored ? toggle.indicator.width + toggle.spacing : 0
                Accessible.ignored: true
                text: toggle.text
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
            }
        }

        GridLayout {
            id: fields
            Layout.fillWidth: true
            enabled: root.scheduled
            Layout.minimumWidth: 0
            readonly property real clockWidth: from.Layout.minimumWidth + to.Layout.minimumWidth + columnSpacing
            columns: root.width < clockWidth ? 1
                : (root.width < clockWidth + day.Layout.minimumWidth + columnSpacing ? 2 : 3)
            rowSpacing: 4
            columnSpacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                FieldLabel { text: root.fromLabel }
                ClockField {
                    id: from
                    objectName: "scheduleFrom"
                    Accessible.name: root.fromLabel
                    minutes: root.startMinutes
                    onEdited: value => root.startMinutes = value
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                FieldLabel { text: root.toLabel }
                ClockField {
                    id: to
                    objectName: "scheduleTo"
                    Accessible.name: root.toLabel
                    minutes: root.endMinutes
                    onEdited: value => root.endMinutes = value
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.columnSpan: fields.columns === 2 ? 2 : 1
                spacing: 4
                FieldLabel { text: root.whenLabel }
                ComboBox {
                    id: day
                    objectName: "scheduleDay"
                    Layout.fillWidth: true
                    Layout.minimumWidth: Math.min(root.width, Math.max(150, widest.width + 62))
                    Layout.preferredWidth: Layout.minimumWidth
                    Accessible.name: root.whenLabel
                    Accessible.description: displayText
                    model: root.days
                    currentIndex: root.dayIndex
                    onActivated: index => root.dayIndex = index
                    wheelEnabled: false
                    contentItem: Label {
                        leftPadding: day.mirrored ? 4 : 12
                        rightPadding: day.mirrored ? 12 : 4
                        text: day.displayText
                        font: day.font
                        color: day.enabled ? root.Material.foreground : root.secondaryInk
                        textFormat: Text.PlainText
                        verticalAlignment: Text.AlignVCenter
                        wrapMode: Text.Wrap
                    }
                    FieldOutline { visible: day.enabled && !day.activeFocus && !day.hovered }
                    popup.width: Math.max(day.width, widest.width + 40)
                    popup.popupType: Popup.Window
                    popup.height: Math.min(360, popup.contentItem.implicitHeight + 16)
                    TextMetrics {
                        id: widest
                        font: day.font
                        text: root.days.reduce((a, b) => a.length > b.length ? a : b, "")
                    }
                }
            }
        }
    }

    Label {
        id: errorHint
        objectName: "timeError"
        width: parent.width
        y: layout.implicitHeight + 8
        visible: from.invalid || to.invalid
        wrapMode: Text.Wrap
        text: qsTr("Use 00:00–23:59. Invalid edits are discarded.")
        color: root.dark ? "#ffb4ab" : "#b3261e"
    }
}
