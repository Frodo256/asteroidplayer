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
import org.asteroid.player 1.0
import Nemo.KeepAlive 1.2

Application {
    id: app

    BluetoothStatus { id: btStatus }

    PlayerManager {
        id: playerObj
        objectName: "playerObj"
        bluetoothConnected: btStatus.connected
    }

    property bool screenBlacked: false
    property bool blackoutVisible: screenBlacked

    // Plain black background instead of the animated Asteroid mesh colors.
    centerColor: "black"
    outerColor: "black"
    rightIndicVisible: false
    leftIndicVisible: !blackoutVisible
    topIndicVisible: !blackoutVisible
    bottomIndicVisible: false

    property alias player: playerObj

    // Prevent the system from suspending while audio is playing.
    KeepAlive {
        enabled: playerObj.playing
    }

    // AsteroidOS compositor closes the foreground app ~5s after display off.
    // Use the same MCE blanking pause as asteroidgps while playing and for
    // 5 minutes after playback stops, so button controls keep working.
    DisplayBlanking {
        preventBlanking: playerObj.playing || blankingDelayTimer.running
    }

    Timer {
        id: blankingDelayTimer
        interval: 5 * 60 * 1000
        repeat: false
        running: false
    }

    LayerStack {
        id: pageStack
        anchors.fill: parent
        visible: !blackoutVisible
        enabled: !blackoutVisible
        firstPage: playerPageComponent
    }

    Component {
        id: playerPageComponent
        PlayerPage {
            player: playerObj
            onOpenQueue: {
                resetScreenBlackout()
                pageStack.push(queuePageComponent)
            }
            onOpenLibrary: {
                resetScreenBlackout()
                pageStack.push(libraryPageComponent)
            }
        }
    }

    Component {
        id: queuePageComponent
        QueuePage {
            player: playerObj
        }
    }

    Component {
        id: libraryPageComponent
        LibraryPage {
            player: playerObj
        }
    }

    // OLED power/burn-in workaround: show a black overlay after touch
    // inactivity, regardless of playback state. Only touching the screen
    // dismisses it; button gestures leave it in place.
    function resetScreenBlackout() {
        screenBlacked = false
        screenBlackoutTimer.restart()
        blankingDelayTimer.restart()
    }

    Timer {
        id: screenBlackoutTimer
        interval: 15000
        repeat: false
        running: true
        onTriggered: screenBlacked = true
    }

    // Playback state changes via the watch button still count as activity
    // for keeping the app alive, but never uncover the black overlay.
    Connections {
        target: playerObj
        function onPlaybackStateChanged() {
            if (!playerObj.playing)
                blankingDelayTimer.restart()
        }
    }

    // Reset inactivity timers on normal touch interaction.
    MouseArea {
        anchors.fill: parent
        z: 100
        enabled: !blackoutVisible
        propagateComposedEvents: true
        onPressed: (mouse) => {
            resetScreenBlackout()
            mouse.accepted = false
        }
        onPositionChanged: (mouse) => {
            resetScreenBlackout()
            mouse.accepted = false
        }
    }

    // Pure black overlay; tap to restore UI.
    Rectangle {
        anchors.fill: parent
        z: 1000
        color: "black"
        visible: blackoutVisible
        enabled: visible

        MouseArea {
            anchors.fill: parent
            onClicked: resetScreenBlackout()
            onPressed: resetScreenBlackout()
        }
    }

    // Disable the mesh animation itself, not merely hide it with black colors.
    Component.onCompleted: {
        for (var i = 0; i < app.children.length; ++i) {
            var child = app.children[i]
            if (child && child.animated !== undefined)
                child.animated = false
        }
        blankingDelayTimer.restart()
    }
}
