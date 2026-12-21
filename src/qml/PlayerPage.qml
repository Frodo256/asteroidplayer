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
    signal openQueue()
    signal openLibrary()

    property bool scrubbing: false
    property int scrubDirection: 0 // +1 forward, -1 backward
    property real scrubElapsedMs: 0
    property real scrubHoldMs: 0
    property bool scrubPending: false
    property double scrubPositionMs: 0
    property bool scrubWasPlaying: false

    function stopScrub(resetPosition) {
        scrubPending = false
        scrubbing = false
        scrubDirection = 0
        scrubElapsedMs = 0
        scrubHoldMs = 0
        scrubWasPlaying = false
        if (resetPosition)
            scrubPositionMs = 0
        scrubTimer.stop()
    }

    function resumeDownloadsAfterScrub() {
        // Delay resume so the seek can complete before a new prefetch download
        // competes with the stream on the watch.
        resumeDownloadsTimer.restart()
    }

    Timer {
        id: resumeDownloadsTimer
        interval: 1500
        repeat: false
        onTriggered: if (player) player.setCacheDownloadsPaused(false)
    }

    function scrubRate() {
        var t = Math.min(scrubElapsedMs / 10000.0, 1.0)
        return 5.0 + 95.0 * t
    }

    Timer {
        id: scrubTimer
        interval: 50
        repeat: true
        onTriggered: {
            if (!root.player) { root.stopScrub(true); return }
            if (root.scrubPending) {
                root.scrubHoldMs += interval
                if (root.scrubHoldMs >= 250) {
                    root.scrubPending = false
                    root.scrubbing = true
                    root.scrubElapsedMs = 0
                    root.scrubPositionMs = root.player.positionMs
                    root.scrubWasPlaying = root.player.playing
                    if (root.scrubWasPlaying)
                        root.player.pause()
                } else {
                    return
                }
            }
            if (root.scrubbing) {
                var rate = root.scrubRate()
                var delta = rate * interval
                var target = root.scrubPositionMs + root.scrubDirection * delta
                var dur = root.player.durationMs
                if (dur > 0 && target > dur) target = dur
                if (target < 0) target = 0
                root.scrubPositionMs = target
                root.scrubElapsedMs += interval
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
    }

    Canvas {
        id: progressRing
        anchors.fill: parent
        antialiasing: true
        visible: player && player.durationMs > 0

        property real displayPositionMs: (root.scrubbing ? root.scrubPositionMs : (player ? player.positionMs : 0))
        property real progress: (player && player.durationMs > 0) ? Math.min(displayPositionMs / player.durationMs, 1.0) : 0
        onProgressChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Component.onCompleted: requestPaint()

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var cx = width / 2
            var cy = height / 2
            var lineW = 4
            var r = Math.min(cx, cy) - lineW / 2
            var start = -Math.PI / 2
            var end = start + progress * Math.PI * 2

            // background track
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2, false)
            ctx.lineWidth = lineW
            ctx.strokeStyle = "#22ffffff"
            ctx.stroke()

            // progress
            ctx.beginPath()
            ctx.arc(cx, cy, r, start, end, false)
            ctx.lineWidth = lineW
            ctx.lineCap = "round"
            ctx.strokeStyle = "#8fd3a8"
            ctx.stroke()
        }
    }

    Text {
        id: songMeasure
        visible: false
        font: songLabel.font
        text: songLabel.text
    }

    Marquee {
        id: songLabel
        font.bold: true
        anchors.top: parent.top
        anchors.topMargin: Dims.h(10)
        anchors.horizontalCenter: parent.horizontalCenter
        height: Dims.h(10)
        width: Math.min(songMeasure.implicitWidth, DeviceSpecs.hasRoundScreen ? Dims.w(60) : Dims.w(80))
        text: player && player.queueCount > 0
              ? (player.currentTitle !== "" ? player.currentTitle : qsTr("Unknown track"))
              : qsTr("Music Library")
    }

    MouseArea {
        anchors.fill: songLabel
        onClicked: root.openLibrary()
    }

    Text {
        id: artistMeasure
        visible: false
        font: artistLabel.font
        text: artistLabel.text
    }

    Marquee {
        id: artistLabel
        anchors.top: songLabel.bottom
        anchors.topMargin: -Dims.h(1)
        anchors.horizontalCenter: parent.horizontalCenter
        height: Dims.h(8)
        width: Math.min(artistMeasure.implicitWidth, DeviceSpecs.hasRoundScreen ? Dims.w(70) : Dims.w(80))
        text: player ? (player.currentArtist !== "" ? player.currentArtist : player.statusText) : ""
    }

    Label {
        anchors.top: artistLabel.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Dims.w(80)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        font.pixelSize: Dims.l(5)
        color: "#ffcc66"
        visible: player && player.cacheDisabled && player.cacheWarning !== ""
        text: player ? player.cacheWarning : ""
    }

    IconButton {
        id: previousButton
        anchors {
            left: parent.left
            verticalCenter: parent.verticalCenter
            leftMargin: Dims.iconButtonMargin
        }
        iconName: "ios-arrow-dropleft"
        enabled: false
        opacity: 1.0
    }

    MouseArea {
        anchors.fill: previousButton
        onPressed: {
            resumeDownloadsTimer.stop()
            if (player)
                player.setCacheDownloadsPaused(true)
            root.scrubPending = true
            root.scrubbing = false
            root.scrubDirection = -1
            root.scrubHoldMs = 0
            root.scrubElapsedMs = 0
            root.scrubPositionMs = player ? player.positionMs : 0
            root.scrubWasPlaying = false
            scrubTimer.restart()
        }
        onReleased: {
            if (root.scrubbing) {
                var target = root.scrubPositionMs
                var wasPlaying = root.scrubWasPlaying
                root.stopScrub(true)
                if (player) {
                    player.seek(target)
                    if (wasPlaying) player.play()
                }
            } else {
                root.stopScrub(true)
                if (player) player.previous()
            }
            root.resumeDownloadsAfterScrub()
        }
        onCanceled: {
            var wasScrubbing = root.scrubbing
            var target = root.scrubPositionMs
            var wasPlaying = root.scrubWasPlaying
            root.stopScrub(true)
            if (wasScrubbing && player) {
                player.seek(target)
                if (wasPlaying) player.play()
            }
            root.resumeDownloadsAfterScrub()
        }
    }

    IconButton {
        id: playButton
        anchors.centerIn: parent
        width: Dims.w(40)
        height: width
        iconName: player && player.playing ? "ios-pause" : "ios-play"
        onClicked: if (player) player.togglePlayPause()
    }

    IconButton {
        id: nextButton
        anchors {
            right: parent.right
            verticalCenter: parent.verticalCenter
            rightMargin: Dims.iconButtonMargin
        }
        iconName: "ios-arrow-dropright"
        enabled: false
        opacity: 1.0
    }

    MouseArea {
        anchors.fill: nextButton
        onPressed: {
            resumeDownloadsTimer.stop()
            if (player)
                player.setCacheDownloadsPaused(true)
            root.scrubPending = true
            root.scrubbing = false
            root.scrubDirection = 1
            root.scrubHoldMs = 0
            root.scrubElapsedMs = 0
            root.scrubPositionMs = player ? player.positionMs : 0
            root.scrubWasPlaying = false
            scrubTimer.restart()
        }
        onReleased: {
            if (root.scrubbing) {
                var target = root.scrubPositionMs
                var wasPlaying = root.scrubWasPlaying
                root.stopScrub(true)
                if (player) {
                    player.seek(target)
                    if (wasPlaying) player.play()
                }
            } else {
                root.stopScrub(true)
                if (player) player.next()
            }
            root.resumeDownloadsAfterScrub()
        }
        onCanceled: {
            var wasScrubbing = root.scrubbing
            var target = root.scrubPositionMs
            var wasPlaying = root.scrubWasPlaying
            root.stopScrub(true)
            if (wasScrubbing && player) {
                player.seek(target)
                if (wasPlaying) player.play()
            }
            root.resumeDownloadsAfterScrub()
        }
    }

    Item {
        id: volumeRow
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.h(7) + 25
        width: volumeDownButton.width + 5 + volumeBar.width + 5 + volumeUpButton.width
        height: Dims.l(14)

        IconButton {
            id: volumeDownButton
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.l(14)
            height: width
            iconName: "ios-volume-down"
            onClicked: volumeControl.decreaseVolume()
        }

        Rectangle {
            id: volumeBar
            anchors.left: volumeDownButton.right
            anchors.leftMargin: 5
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.w(21)
            height: Dims.l(3)
            radius: height / 2
            color: "#33ffffff"

            Rectangle {
                width: parent.width * volumeControl.volume / 100
                height: parent.height
                radius: parent.radius
                color: "#8fd3a8"
            }
        }

        Label {
            anchors.horizontalCenter: volumeBar.horizontalCenter
            anchors.top: volumeBar.bottom
            anchors.topMargin: Dims.h(0.5)
            font.pixelSize: Dims.l(3)
            color: "#cccccc"
            text: volumeControl.volume + "%"
        }

        IconButton {
            id: volumeUpButton
            anchors.left: volumeBar.right
            anchors.leftMargin: 5
            anchors.verticalCenter: parent.verticalCenter
            width: Dims.l(14)
            height: width
            iconName: "ios-volume-up"
            onClicked: volumeControl.increaseVolume()
        }
    }

    Item {
        id: queueButtonWrapper
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Dims.h(1)
        width: Dims.l(10) + 5
        height: width

        IconButton {
            id: queueButton
            anchors.fill: parent
            iconName: "ios-list"
        }

        // Transparent touch target: 20px larger than the visible button.
        MouseArea {
            anchors.centerIn: parent
            width: parent.width + 20
            height: parent.height + 20
            onClicked: root.openQueue()
        }
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: volumeRow.top
        anchors.bottomMargin: Dims.h(1)
        font.pixelSize: Dims.l(5)
        color: "#cccccc"
        text: player ? qsTr("%1 tracks").arg(player.queueCount) : ""
        visible: player && player.queueCount > 0
    }
}
