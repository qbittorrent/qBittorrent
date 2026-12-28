// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../../src/gui/desktopstyle"

Item {
    id: demo
    width: 720
    height: 480
    Navigation {
        width: 180
        height: parent.height
        id: nav
        labels: ["Behavior", "Downloads", "Connection", "Speed", "BitTorrent", "Search", "RSS", "Web UI", "Advanced"]
        currentIndex: 3
    }
    Schedule {
        id: schedule
        x: 180
        width: parent.width - x
        title: "Schedule the use of alternative rate limits"
        fromLabel: "From:"
        toLabel: "To:"
        whenLabel: "When:"
        days: ["Every day", "Weekdays", "Weekends", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
        dayIndex: 1
        scheduled: true
        startMinutes: 480
        endMinutes: 1200
    }
    TestCase {
        name: "QuickMaterial"
        when: windowShown
        property Item start
        property Item end
        property Item combo
        property Item toggle
        property Item pages
        function initTestCase() {
            start = findChild(demo, "scheduleFrom")
            end = findChild(demo, "scheduleTo")
            combo = findChild(demo, "scheduleDay")
            toggle = findChild(demo, "scheduleToggle")
            pages = findChild(demo, "settingsPages")
        }
        function init() {
            nav.currentIndex = 3
            schedule.scheduled = true
            schedule.width = demo.width - schedule.x
            schedule.startMinutes = 480
            schedule.endMinutes = 1200
            schedule.dayIndex = 1
        }

        function test_navigation() {
            tryCompare(pages, "currentIndex", 3)
            pages.forceActiveFocus()
            keyClick(Qt.Key_Up)
            compare(nav.currentIndex, 2)
            compare(pages.currentIndex, 2)
            keyClick(Qt.Key_End)
            compare(nav.currentIndex, 8)
            nav.currentIndex = 3
            tryCompare(pages, "currentIndex", 3)
            tryVerify(() => pages.itemAtIndex(0) !== null)
            mouseClick(pages.itemAtIndex(0))
            compare(nav.currentIndex, 0)
        }

        function test_disabled() {
            toggle.forceActiveFocus()
            keyClick(Qt.Key_Space)
            compare(schedule.scheduled, false)
            compare(start.enabled, false)
            compare(end.enabled, false)
            compare(combo.enabled, false)
            keyClick(Qt.Key_Space)
            compare(schedule.scheduled, true)
            compare(start.enabled, true)
            keyClick(Qt.Key_Tab)
            verify(start.activeFocus)
            keyClick(Qt.Key_Tab)
            verify(end.activeFocus)
            keyClick(Qt.Key_Tab)
            verify(combo.activeFocus)
        }

        function test_edit() {
            start.forceActiveFocus()
            start.selectAll()
            keyClick("2")
            keyClick("1")
            keyClick("4")
            keyClick("3")
            compare(start.text, "21:43")
            compare(schedule.startMinutes, 1303)
            start.selectAll()
            keyClick("0")
            end.forceActiveFocus()
            compare(start.text, "21:43")
            compare(schedule.startMinutes, 1303)
            start.forceActiveFocus()
            start.cursorPosition = 3
            keyClick(Qt.Key_Up)
            compare(start.text, "21:44")
            compare(schedule.startMinutes, 1304)
            start.cursorPosition = 1
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Up)
            compare(start.text, "00:44")
        }

        function test_dayPicker() {
            combo.forceActiveFocus()
            keyClick(Qt.Key_Down)
            compare(schedule.dayIndex, 2)
            keyClick(Qt.Key_Up)
            compare(schedule.dayIndex, 1)
            compare(combo.currentText, "Weekdays")
        }

        function test_partialInput() {
            schedule.endMinutes = 480
            end.forceActiveFocus()
            end.cursorPosition = 0
            keyClick("1")
            keyClick("2")
            keyClick("4")
            keyClick("5")
            compare(end.text, "12:45")
            compare(schedule.endMinutes, 765)
            end.selectAll()
            keyClick("2")
            keyClick("4")
            keyClick("7")
            keyClick("1")
            start.forceActiveFocus()
            compare(end.text, "12:45")
            compare(schedule.endMinutes, 765)
        }

        function test_replaceWithoutSelection() {
            const previousHeight = schedule.implicitHeight
            start.forceActiveFocus()
            start.cursorPosition = 0
            for (const digit of "1999")
                keyClick(digit)
            compare(schedule.startMinutes, 480)
            verify(findChild(demo, "timeError").visible)
            compare(schedule.implicitHeight, previousHeight)
            keyClick(Qt.Key_Tab)
            compare(start.text, "08:00")
            compare(schedule.startMinutes, 480)
            verify(!findChild(demo, "timeError").visible)
        }

        function test_arabicDigits() {
            start.forceActiveFocus()
            start.remove(0, 5)
            start.insert(0, "٢١:٤٣")
            end.forceActiveFocus()
            compare(schedule.startMinutes, 1303)
        }

        function test_width() {
            schedule.width = 244
            tryVerify(() => combo.mapToItem(schedule, 0, 0).y > end.mapToItem(schedule, 0, 0).y)
            waitForPolish(schedule)
            for (let item of [start, end, combo]) {
                let p = item.mapToItem(schedule, item.width, item.height)
                verify(p.x <= schedule.width + 1)
                verify(p.y <= schedule.height + 1)
            }
        }
    }
}
