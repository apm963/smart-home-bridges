# mac_media_bridge

Puts this Mac's play/pause under Home Assistant control, so a presence automation can pause the music when the room empties and resume it afterwards. It also adds a button that puts the Mac to sleep. A small Python agent watches the Mac's Now Playing state (the one in the menu bar) and shows up in Home Assistant as the "Mac Media" device through MQTT discovery.

Not a microcontroller project: it runs on the Mac as a launchd agent.

- **Tested with:** macOS 26.6.2, media-control 0.9.0, paho-mqtt 2.2.0, Python 3.14
- **Tested player:** YouTube Music as a Chrome app. Reading the state, play and pause were confirmed with it.

## Entities

| Entity | Type | Behaviour |
|---|---|---|
| Playing | switch | Whether something is playing. Turning it on or off sends play or pause |
| Now Playing | sensor | `Artist - Title` of the current track. Chrome's incognito media ("A site is playing media") is ignored: neither this sensor nor Playing follows it |
| Volume | number | The Mac's system output volume, 0 to 100. Changes made on the Mac show up within 2 s. Not published while the output device has no volume control |
| Pause for Away | button | Pauses if something is playing, and remembers that it did |
| Resume from Away | button | Plays only if Pause for Away was what stopped the music and nobody has pressed play since |
| Sleep | button | Puts the Mac to sleep with `pmset sleepnow`, the same sleep as the Apple menu's Sleep. The device then goes unavailable until the Mac wakes |

The two buttons are meant for a presence automation: press Pause for Away when the room empties and Resume from Away when it is occupied again. Music that was already paused stays paused, and music you paused yourself is not restarted. To never resume automatically, leave the second button out of the automation.

Everything acts on whichever app owns Now Playing, so a YouTube video in a browser tab is paused as well.

The device is unavailable in Home Assistant while the Mac is asleep or the agent is not running. The "paused by Away" memory is kept in the agent only, so restarting the agent forgets it.

## Setup

1. Install [media-control](https://github.com/ungive/media-control):

   ```sh
   brew tap ungive/media-control
   brew install media-control
   media-control test && echo ok
   ```

2. Copy `config.example.toml` to `config.toml` and fill in the MQTT broker details.

3. Install and start the agent:

   ```sh
   ./install.sh
   ```

   This creates `.venv`, installs paho-mqtt and loads `~/Library/LaunchAgents/com.apm963.mac-media-bridge.plist`, which starts the agent at login and restarts it if it exits. Run it again after moving the folder.

4. Read the log:

   ```sh
   tail -f ~/Library/Logs/mac_media_bridge.log
   ```

   A healthy start prints `Started as mac_media_<host>` and `MQTT connected`, then a `Playing:` or `Paused:` line on every change.

To run it in the foreground instead: `.venv/bin/python media_bridge.py`. To stop and remove the agent:

```sh
launchctl bootout gui/$(id -u)/com.apm963.mac-media-bridge
rm ~/Library/LaunchAgents/com.apm963.mac-media-bridge.plist
```

## Files

- `media_bridge.py`: the agent
- `config.example.toml`: template for the gitignored `config.toml`
- `install.sh`: virtualenv and launchd setup
- `requirements.txt`: Python dependencies

## Notes

- **media-control depends on a private macOS framework** (MediaRemote), reached through a workaround since macOS 15.4. A macOS update can break it; `media-control test` says whether it still works.
- **While incognito media owns Now Playing, the state is frozen** at what it was before, and play and pause commands still go to the incognito media, because macOS routes them to the Now Playing owner. The state catches up at the next event from other media.
- **Commands are ignored when retained**, so a stale message on the broker cannot start or stop the music, or put the Mac to sleep, when the agent reconnects.
- **The device ID comes from the Mac's host name**, so renaming the Mac creates a new device in Home Assistant.
