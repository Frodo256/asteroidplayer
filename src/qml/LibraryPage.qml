/*
 * Copyright (C) 2026 - AsteroidOS Project
 */

import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.player 1.0

Item {
    id: root
    property var player

    LibraryBrowser {
        id: browser
        Component.onCompleted: openRoot()
    }

    property var selectedMap: ({})
    property int selectedCount: 0
    property var pendingTracks: []
    property string pendingName: ""
    property double pendingTotalMs: 0
    property bool contextOpen: false

    function formatMs(ms) {
        if (ms <= 0) return "0:00"
        var totalSeconds = Math.floor(ms / 1000)
        var hours = Math.floor(totalSeconds / 3600)
        var minutes = Math.floor((totalSeconds % 3600) / 60)
        var seconds = totalSeconds % 60
        if (hours > 0)
            return hours + ":" + (minutes < 10 ? "0" : "") + minutes + ":" + (seconds < 10 ? "0" : "") + seconds
        return minutes + ":" + (seconds < 10 ? "0" : "") + seconds
    }

    function clearSelection() {
        selectedMap = ({})
        selectedCount = 0
    }

    function isSelected(itemId) {
        return selectedMap.hasOwnProperty(itemId)
    }

    function toggleSelection(item) {
        var map = {}
        for (var k in selectedMap)
            map[k] = selectedMap[k]
        if (map.hasOwnProperty(item.id)) {
            delete map[item.id]
        } else {
            map[item.id] = item
        }
        // Reassign a new object so QML bindings update reliably.
        selectedMap = map
        var c = 0
        for (var k in map) c++
        selectedCount = c
    }

    function selectedItems() {
        var items = []
        for (var k in selectedMap)
            items.push(selectedMap[k])
        return items
    }

    function openContextForSelection() {
        var items = selectedItems()
        if (items.length === 0)
            return
        browser.fetchTracksForItems(items)
    }

    Connections {
        target: browser
        function onTracksReady(tracks, totalMs, name) {
            root.pendingTracks = tracks
            root.pendingTotalMs = totalMs
            root.pendingName = name
            root.contextOpen = tracks.length > 0
        }
        function onPathChanged() {
            root.clearSelection()
        }
    }

    PageHeader {
        id: header
        text: browser.currentTitle
    }

    Item {
        id: controlsRow
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: Dims.h(10)

        Item {
            id: upButtonWrapper
            anchors.left: parent.left
            anchors.leftMargin: (DeviceSpecs.hasRoundScreen ? Dims.w(14) : Dims.w(8)) + 15
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.l(9)
            height: width

            IconButton {
                id: upButton
                anchors.fill: parent
                iconName: "ios-arrow-back"
                enabled: browser.canGoUp
                opacity: enabled ? 1.0 : 0.35
            }

            // Transparent touch target: 20px larger than the visible icon.
            MouseArea {
                anchors.centerIn: parent
                width: parent.width + 20
                height: parent.height + 20
                enabled: browser.canGoUp
                onClicked: if (browser.canGoUp) browser.goUp()
            }
        }

        Rectangle {
            id: menuButton
            anchors.right: parent.right
            anchors.rightMargin: (DeviceSpecs.hasRoundScreen ? Dims.w(14) : Dims.w(8)) + 15
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.l(9)
            height: width
            radius: width / 2
            color: (menuPress.pressed && root.selectedCount > 0) ? "#44ffffff" : "transparent"
            opacity: root.selectedCount > 0 ? 1.0 : 0.35

            Label {
                anchors.centerIn: parent
                text: "⋮"
                font.pixelSize: Dims.l(7)
                font.bold: true
                color: "#ffffff"
            }

            // Transparent touch target: 20px larger than the visible button.
            MouseArea {
                id: menuPress
                anchors.centerIn: parent
                width: parent.width + 20
                height: parent.height + 20
                enabled: root.selectedCount > 0
                onClicked: root.openContextForSelection()
            }
        }
    }

    Label {
        id: statusLabel
        anchors.top: controlsRow.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        visible: browser.statusText !== ""
        font.pixelSize: Dims.l(5)
        color: "#cccccc"
        text: browser.statusText
        z: 2
    }

    ListView {
        id: list
        anchors.top: controlsRow.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.h(4)
        clip: true
        model: browser

        delegate: Item {
            width: list.width
            height: Dims.h(16)

            property bool selected: root.isSelected(model.itemId)

            Rectangle {
                anchors.fill: parent
                color: selected ? "#338fd3a8" : (pressArea.pressed ? "#22ffffff" : "transparent")
            }

            Rectangle {
                visible: selected
                anchors.left: parent.left
                anchors.leftMargin: Dims.w(2)
                anchors.verticalCenter: parent.verticalCenter
                width: Dims.l(2)
                height: parent.height * 0.55
                radius: width / 2
                color: "#8fd3a8"
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: Dims.w(10)
                anchors.right: rightMark.left
                anchors.rightMargin: Dims.w(2)
                spacing: Dims.h(0.5)

                Label {
                    width: parent.width
                    font.pixelSize: Dims.l(6)
                    elide: Text.ElideRight
                    text: model.name
                }

                Label {
                    width: parent.width
                    font.pixelSize: Dims.l(4)
                    color: "#cccccc"
                    elide: Text.ElideRight
                    text: model.isFolder ? model.itemType : model.subtitle
                }
            }

            Label {
                id: rightMark
                anchors.right: parent.right
                anchors.rightMargin: Dims.w(8)
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: Dims.l(6)
                color: selected ? "#8fd3a8" : "#aaaaaa"
                text: selected ? "✓" : (model.isFolder ? "›" : "")
                visible: text !== ""
            }

            MouseArea {
                id: pressArea
                anchors.fill: parent
                pressAndHoldInterval: 250
                onClicked: {
                    if (model.isFolder) {
                        browser.openIndex(index)
                    } else {
                        root.toggleSelection({
                            id: model.itemId,
                            name: model.name,
                            isFolder: false,
                            durationMs: model.durationMs,
                            artist: model.subtitle,
                            album: ""
                        })
                    }
                }
                onPressAndHold: {
                    root.toggleSelection({
                        id: model.itemId,
                        name: model.name,
                        isFolder: model.isFolder,
                        durationMs: model.durationMs,
                        artist: model.isFolder ? "" : model.subtitle,
                        album: ""
                    })
                }
            }
        }
    }

    // Context menu overlay for selected items
    Rectangle {
        anchors.fill: parent
        color: "#cc000000"
        visible: root.contextOpen
        z: 20

        MouseArea {
            anchors.fill: parent
            onClicked: root.contextOpen = false
        }

        Rectangle {
            id: menuCard
            anchors.fill: parent
            color: "#0d1711"

            MouseArea { anchors.fill: parent } // block click-through

            Column {
                id: menuColumn
                anchors.centerIn: parent
                width: parent.width - Dims.w(12)
                spacing: Dims.h(1.5)

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: Dims.l(7)
                    font.bold: true
                    elide: Text.ElideRight
                    text: root.pendingName
                }

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: Dims.l(5)
                    color: "#cfe8d8"
                    text: qsTr("%1 tracks · %2").arg(root.pendingTracks.length).arg(root.formatMs(root.pendingTotalMs))
                }

                Rectangle { width: parent.width; height: 1; color: "#33ffffff" }

                MouseArea {
                    width: parent.width
                    height: Dims.h(16)
                    onClicked: {
                        if (player) player.addTracks(root.pendingTracks)
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#2e7d4f"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Add to queue"); font.pixelSize: Dims.l(6) }
                }

                MouseArea {
                    width: parent.width
                    height: Dims.h(16)
                    onClicked: {
                        if (player) player.playNext(root.pendingTracks)
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#2a6fb0"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Play next"); font.pixelSize: Dims.l(6) }
                }

                MouseArea {
                    width: parent.width
                    height: Dims.h(16)
                    onClicked: {
                        if (player) player.replaceQueue(root.pendingTracks)
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#b06a2a"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Replace queue"); font.pixelSize: Dims.l(6) }
                }

                MouseArea {
                    width: parent.width
                    height: Dims.h(16)
                    onClicked: root.contextOpen = false
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#a33b3b"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Close"); font.pixelSize: Dims.l(6) }
                }
            }
        }
    }
}
