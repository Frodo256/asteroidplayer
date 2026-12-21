# Asteroid Player

A Jellyfin music player for AsteroidOS, developed and tested on the TicWatch Pro 2020.

Browse the Jellyfin music library, build a persistent queue, and cache tracks ahead for offline playback. Includes a scrub gesture, system volume control, a 10-band EQ and automatic pause on Bluetooth disconnect.

Configure the server with `config.example.ini` -> `~/.config/asteroidplayer/config.ini` on the watch.

## Build and install

Cross-build with the Qt 6 nightly SDK, then install the generated `.ipk` on the watch with `opkg`.
