/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

import QtQuick
import org.asteroid.controls
import org.asteroid.utils

Item {
    id: root
    property var player
    property var selectedMap: ({})
    property int selectedCount: 0
    property bool contextOpen: false

    function clearSelection() {
        selectedMap = ({})
        selectedCount = 0
    }

    function isSelected(itemId) {
        return selectedMap.hasOwnProperty(itemId)
    }

    function toggleSelection(itemId) {
        var map = {}
        for (var k in selectedMap)
            map[k] = selectedMap[k]
        if (map.hasOwnProperty(itemId)) {
            delete map[itemId]
        } else {
            map[itemId] = true
        }
        // Reassign a new object so QML bindings update reliably.
        selectedMap = map
        var c = 0
        for (var k in map) c++
        selectedCount = c
    }

    function selectedIds() {
        var ids = []
        for (var k in selectedMap)
            ids.push(k)
        return ids
    }

    function openContextForSelection() {
        if (root.selectedCount === 0)
            return
        root.contextOpen = true
    }

    Connections {
        target: player
        function onQueueChanged() { root.clearSelection() }
    }

    PageHeader {
        id: header
        text: ""
    }

    Item {
        id: controlsRow
        anchors.top: header.bottom
        anchors.topMargin: -25
        anchors.left: parent.left
        anchors.right: parent.right
        height: Dims.h(10)

        Item {
            id: shuffleButtonWrapper
            anchors.left: parent.left
            anchors.leftMargin: (DeviceSpecs.hasRoundScreen ? Dims.w(14) : Dims.w(8)) + 15
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.l(9)
            height: width

            IconButton {
                id: shuffleButton
                anchors.fill: parent
                iconName: "ios-shuffle"
                opacity: player && player.shuffled ? 1.0 : 0.35
            }

            // Transparent touch target: 20px larger than the visible button.
            MouseArea {
                anchors.centerIn: parent
                width: parent.width + 20
                height: parent.height + 20
                onClicked: if (player) player.toggleShuffle()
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

        Column {
            anchors.left: shuffleButtonWrapper.right
            anchors.leftMargin: 5
            anchors.right: menuButton.left
            anchors.rightMargin: 5
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -15
            spacing: Dims.h(0.5)

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4)
                font.bold: true
                color: player && player.caching ? "#ffffff" : "#8fd3a8"
                elide: Text.ElideRight
                text: player && player.caching ? qsTr("Caching") : qsTr("Cached")
            }

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4)
                color: "#8fd3a8"
                elide: Text.ElideRight
                text: player ? qsTr("%1 tracks (%2)").arg(player.cachedAheadCount).arg(player.cachedAheadTime) : ""
            }

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4)
                color: "#cfe8d8"
                elide: Text.ElideRight
                text: player ? qsTr("cache: %1 mb").arg(Math.round(player.cacheSizeBytes / 1048576)) : ""
            }
        }
    }

    Rectangle {
        id: infoBar
        anchors.top: controlsRow.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        property bool hasInfo: player ? (player.offline || (player.cacheDisabled && player.cacheWarning !== "")) : false
        height: hasInfo ? infoColumn.implicitHeight + Dims.h(1) : 0
        color: "transparent"

        Column {
            id: infoColumn
            anchors.centerIn: parent
            width: parent.width
            spacing: Dims.h(1)

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4)
                color: "#8fd3a8"
                visible: player && player.offline
                text: qsTr("Offline - cached tracks only")
            }

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4)
                color: "#ffcc66"
                visible: player && player.cacheDisabled && player.cacheWarning !== ""
                wrapMode: Text.WordWrap
                text: player ? player.cacheWarning : ""
            }
        }
    }

    ListView {
        id: queueList
        anchors.top: infoBar.bottom
        anchors.topMargin: 5
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.h(4)
        clip: true
        model: player
        currentIndex: player ? player.currentIndex : -1

        Component.onCompleted: {
            if (player && player.currentIndex >= 0) {
                var index = player.currentIndex
                Qt.callLater(function() { queueList.positionViewAtIndex(index, ListView.Center) })
            }
        }

        delegate: Item {
            width: queueList.width
            height: Dims.h(18)

            property bool selected: root.isSelected(model.itemId)

            Rectangle {
                anchors.fill: parent
                color: selected ? "#338fd3a8" : (model.isCurrent ? "#33ffffff" : (pressArea.pressed ? "#22ffffff" : "transparent"))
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
                anchors.right: cachedLabel.left
                anchors.rightMargin: Dims.w(2)
                spacing: Dims.h(0.5)

                Label {
                    width: parent.width
                    font.pixelSize: Dims.l(6)
                    font.bold: model.isCurrent
                    elide: Text.ElideRight
                    text: model.title
                }

                Label {
                    width: parent.width
                    font.pixelSize: Dims.l(4)
                    color: "#cccccc"
                    elide: Text.ElideRight
                    text: model.artist !== "" ? model.artist : model.album
                }
            }

            Label {
                id: cachedLabel
                anchors.right: parent.right
                anchors.rightMargin: Dims.w(8)
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: Dims.l(6)
                color: selected || model.isCached ? "#8fd3a8" : "#888888"
                text: selected ? "✓" : (model.isCached ? "●" : "")
                visible: text !== ""
            }

            MouseArea {
                id: pressArea
                anchors.fill: parent
                pressAndHoldInterval: 250
                onClicked: if (player) player.playIndex(index)
                onPressAndHold: root.toggleSelection(model.itemId)
            }
        }
    }

    Label {
        anchors.centerIn: queueList
        visible: !player || player.queueCount === 0
        font.pixelSize: Dims.l(6)
        color: "#cccccc"
        text: qsTr("No tracks")
    }

    // Context menu overlay for selected queue items.
    Rectangle {
        anchors.fill: parent
        color: "#cc000000"
        visible: root.contextOpen
        z: 20

        MouseArea {
            anchors.fill: parent
            onClicked: {
                root.contextOpen = false
                root.clearSelection()
            }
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
                    text: qsTr("%1 tracks selected").arg(root.selectedCount)
                }

                Rectangle { width: parent.width; height: 1; color: "#33ffffff" }

                MouseArea {
                    width: parent.width
                    height: Dims.h(22)
                    onClicked: {
                        if (player) player.removeTracks(root.selectedIds())
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#b06a2a"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Remove from queue"); font.pixelSize: Dims.l(6) }
                }

                MouseArea {
                    width: parent.width
                    height: Dims.h(22)
                    onClicked: {
                        if (player) player.playNext(root.selectedIds())
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#2a6fb0"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Play next"); font.pixelSize: Dims.l(6) }
                }

                MouseArea {
                    width: parent.width
                    height: Dims.h(22)
                    onClicked: {
                        root.contextOpen = false
                        root.clearSelection()
                    }
                    Rectangle { anchors.fill: parent; radius: Dims.l(2); color: "#a33b3b"; opacity: parent.pressed ? 0.8 : 0.45 }
                    Label { anchors.centerIn: parent; text: qsTr("Close"); font.pixelSize: Dims.l(6) }
                }
            }
        }
    }
}
