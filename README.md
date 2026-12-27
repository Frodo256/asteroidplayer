# Asteroid Player

A Jellyfin music player for AsteroidOS, developed and tested on the TicWatch Pro 2020.
Part of my quest to make my TicWatch pro the device I want it to be. 
This is a hobby project I made for personal use and published here in case it helps someone. 
Mostly vibe coded, in case someone cares. I'm open to suggestions on how to improve this.

I wanted a way to listen to my music library directly on the watch instead of simply using the watch as a remote.
Since the TicWatch pro (2020) only has 4gb of storage placing my music library on the watch was not an option so this app streams the music form a Jellyfin server.
## Features
-Basic music player controls (play, pause, forward, back, volume up/down.
-Fast forward/back.
-A library browser you can open by taping on the title of the current song. Opens jellyfin's music folder.
-A queue viewer, the 3 bar button at the bottom.
-A 10 band EQ both for the speaker and bluetooth is avaivable in the apps config file: /home/ceres/.config/asteroidplayer/config.ini

While the app is running, the lower watch button is controlled through the `buttonwatcher` service: single press toggles play/pause, double press goes to the previous track, and long press skips to the next track.

The screen turns black after 15 seconds of touch inactivity regardless of playback state; only touching the screen restores the UI. Display blanking is paused while playing and for 5 minutes after playback stops, so the app stays alive for button control.

## Caching for offline playback
The app creates an up to 500 Mb cache of mp3's on device based on the active queue. At the moment the mp3's are 120kbit (good enough for bt earbuds), this gives you around 8h of offline playback if you are away from the Jellyfin server.

## Jellyfin connection
Configure the Jellyfin URL and API token in `~/.config/asteroidplayer/config.ini` on the watch (`[Server]` `Url` and `ApiToken`).

## Build and install

Cross-build with the Qt 6 nightly SDK, then install the generated `.ipk` on the watch with `opkg`.
