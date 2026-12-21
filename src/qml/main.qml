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
        bluetoothConnected: btStatus.connected
    }

    property bool screenBlacked: false
    property bool blackoutVisible: screenBlacked && playerObj.playing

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
    // Prevent blanking while playing so playback continues; screen stays on.
    DisplayBlanking {
        preventBlanking: playerObj.playing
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

    // OLED power/burn-in workaround: compositor kills app on display off, so we
    // keep display on while playing and show a black overlay after inactivity.
    function resetScreenBlackout() {
        screenBlacked = false
        if (playerObj.playing)
            screenBlackoutTimer.restart()
        else
            screenBlackoutTimer.stop()
    }

    Timer {
        id: screenBlackoutTimer
        interval: 15000
        repeat: false
        running: playerObj.playing && !blackoutVisible
        onTriggered: screenBlacked = true
    }

    Connections {
        target: playerObj
        function onPlaybackStateChanged() {
            if (playerObj.playing)
                screenBlackoutTimer.restart()
            else {
                screenBlacked = false
                screenBlackoutTimer.stop()
            }
        }
    }

    // Navigating between pages counts as interaction.
    Connections {
        target: pageStack
        function onLayersChanged() {
            resetScreenBlackout()
        }
    }

    // Reset inactivity timer on normal interaction while playing.
    MouseArea {
        anchors.fill: parent
        z: 100
        enabled: playerObj.playing && !blackoutVisible
        propagateComposedEvents: true
        onPressed: (mouse) => {
            screenBlackoutTimer.restart()
            mouse.accepted = false
        }
        onPositionChanged: (mouse) => {
            screenBlackoutTimer.restart()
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
    }
}
