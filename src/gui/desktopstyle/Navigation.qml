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
    property list<string> labels
    property list<string> icons
    property int currentIndex: 0

    // A ListView resets its current row when the translated labels are replaced.
    onLabelsChanged: Qt.callLater(() => pages.currentIndex = Qt.binding(() => root.currentIndex))
    color: surface.a > 0 ? surface : (dark ? "#202124" : "#ffffff")
    implicitWidth: 180
    implicitHeight: pages.contentHeight + 12
    Material.theme: dark ? Material.Dark : Material.Light
    Material.accent: dark ? "#9dcaff" : "#135fa9"
    LayoutMirroring.enabled: rightToLeft
    LayoutMirroring.childrenInherit: true

    ListView {
        id: pages
        objectName: "settingsPages"
        Accessible.name: qsTr("Settings categories")
        anchors.fill: parent
        anchors.margins: 6
        clip: true
        focus: true
        activeFocusOnTab: true
        // Row heights can change after the splitter or the window is resized.
        function revealSelection() {
            if (currentIndex >= 0)
                positionViewAtIndex(currentIndex, ListView.Contain)
        }
        onHeightChanged: Qt.callLater(revealSelection)
        onContentHeightChanged: Qt.callLater(revealSelection)
        onCurrentIndexChanged: Qt.callLater(revealSelection)
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationWraps: false
        highlightMoveDuration: 0
        model: root.labels
        currentIndex: root.currentIndex
        spacing: 2
        keyNavigationEnabled: false
        Keys.onDownPressed: root.currentIndex = Math.min(count - 1, root.currentIndex + 1)
        Keys.onUpPressed: root.currentIndex = Math.max(0, root.currentIndex - 1)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                root.currentIndex = event.key === Qt.Key_Home ? 0 : count - 1
                event.accepted = true
            }
        }

        delegate: ItemDelegate {
            id: row
            required property int index
            required property string modelData
            objectName: "settingsPage" + index
            width: pages.width
            height: Math.max(38, contentItem.implicitHeight + 12)
            leftPadding: width < 144 ? 6 : 12
            rightPadding: leftPadding
            topPadding: 6
            bottomPadding: 6
            Accessible.name: modelData
            Accessible.selected: ListView.isCurrentItem
            Accessible.onPressAction: click()
            focusPolicy: Qt.NoFocus
            onClicked: {
                pages.forceActiveFocus(Qt.MouseFocusReason)
                root.currentIndex = index
            }

            background: Rectangle {
                radius: 12
                border.width: row.ListView.isCurrentItem && pages.activeFocus ? 2 : 0
                border.color: root.Material.accent
                color: row.ListView.isCurrentItem
                    ? (root.dark ? "#1c4268" : "#dcecff")
                    : (row.hovered ? (root.dark ? "#333942" : "#eff3f8") : "transparent")
            }
            contentItem: RowLayout {
                spacing: 10
                Image {
                    visible: row.width >= 144
                    source: Qt.resolvedUrl(row.index < root.icons.length ? root.icons[row.index] : "")
                    sourceSize: Qt.size(18, 18)
                    Layout.preferredWidth: 18
                    Layout.preferredHeight: 18
                }
                Label {
                    Accessible.ignored: true
                    horizontalAlignment: Text.AlignLeft
                    text: row.modelData
                    textFormat: Text.PlainText
                    font.weight: row.ListView.isCurrentItem ? Font.DemiBold : Font.Normal
                    color: row.ListView.isCurrentItem ? root.Material.accent : root.Material.foreground
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
            }
        }
        ScrollIndicator.vertical: ScrollIndicator {}
    }
}
