#!/usr/bin/env python3
"""Exposes this Mac's Now Playing state, play/pause and sleep to Home Assistant over MQTT."""

import json
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import tomllib
from pathlib import Path

import paho.mqtt.client as mqtt

VERSION = "0.3.0"
HERE = Path(__file__).resolve().parent

# Chrome reports incognito playback under this title; its events are dropped
IGNORED_TITLES = {"A site is playing media"}
VOLUME_POLL_S = 2

# ---------- Config ----------
with open(HERE / "config.toml", "rb") as f:
  CONFIG = tomllib.load(f)

MQTT_CFG = CONFIG["mqtt"]
DEVICE_NAME = CONFIG.get("device_name", "Mac Media")
HOST = socket.gethostname().split(".")[0]
DEVICE_ID = "mac_media_" + re.sub(r"[^a-z0-9]+", "_", HOST.lower()).strip("_")
MEDIA_CONTROL = (CONFIG.get("media_control") or shutil.which("media-control")
                 or "/opt/homebrew/bin/media-control")

BASE = f"mac_media_bridge/{DEVICE_ID}"
T_STATUS = f"{BASE}/status"
T_PLAYING = f"{BASE}/playing"
T_PLAYING_SET = f"{BASE}/playing/set"
T_TRACK = f"{BASE}/track"
T_PAUSE_AWAY = f"{BASE}/pause_away"
T_RESUME_AWAY = f"{BASE}/resume_away"
T_VOLUME = f"{BASE}/volume"
T_VOLUME_SET = f"{BASE}/volume/set"
T_SLEEP = f"{BASE}/sleep"


def log(msg):
  print(time.strftime("%Y-%m-%d %H:%M:%S"), msg, flush=True)


# ---------- State ----------
lock = threading.Lock()
playing = False
track = ""
away_paused = False  # set when "Pause for Away" was what stopped the music
volume = None  # system output volume, 0-100; None when the output has no volume control


def media(command):
  try:
    subprocess.run([MEDIA_CONTROL, command], check=True, timeout=5)
  except (OSError, subprocess.SubprocessError) as e:
    log(f"media-control {command} failed: {e}")


def osascript(script):
  try:
    return subprocess.run(["/usr/bin/osascript", "-e", script], check=True, timeout=5,
                          capture_output=True, text=True).stdout.strip()
  except (OSError, subprocess.SubprocessError) as e:
    log(f"osascript failed: {e}")
    return ""


def sleep_now():
  try:
    subprocess.run(["/usr/bin/pmset", "sleepnow"], check=True, timeout=5,
                   capture_output=True)
  except (OSError, subprocess.SubprocessError) as e:
    log(f"pmset sleepnow failed: {e}")


def read_volume():
  out = osascript("output volume of (get volume settings)")
  return int(out) if out.isdigit() else None


def publish_state(client):
  with lock:
    state, title, level = playing, track, volume
  client.publish(T_PLAYING, "ON" if state else "OFF", retain=True)
  client.publish(T_TRACK, title[:255], retain=True)
  if level is not None:
    client.publish(T_VOLUME, level, retain=True)


# ---------- Home Assistant discovery ----------
def publish_discovery(client):
  device = {
    "identifiers": [DEVICE_ID],
    "name": DEVICE_NAME,
    "manufacturer": "Apple",
    "model": "Mac",
    "sw_version": VERSION,
  }
  entities = {
    "switch/playing": {
      "name": "Playing",
      "icon": "mdi:play-pause",
      "state_topic": T_PLAYING,
      "command_topic": T_PLAYING_SET,
    },
    "sensor/track": {
      "name": "Now Playing",
      "icon": "mdi:music-note",
      "state_topic": T_TRACK,
    },
    "number/volume": {
      "name": "Volume",
      "icon": "mdi:volume-high",
      "state_topic": T_VOLUME,
      "command_topic": T_VOLUME_SET,
      "min": 0,
      "max": 100,
      "step": 1,
      "unit_of_measurement": "%",
    },
    "button/pause_away": {
      "name": "Pause for Away",
      "icon": "mdi:pause-circle-outline",
      "command_topic": T_PAUSE_AWAY,
    },
    "button/resume_away": {
      "name": "Resume from Away",
      "icon": "mdi:play-circle-outline",
      "command_topic": T_RESUME_AWAY,
    },
    "button/sleep": {
      "name": "Sleep",
      "icon": "mdi:power-sleep",
      "command_topic": T_SLEEP,
    },
  }
  for key, config in entities.items():
    component, object_id = key.split("/")
    config.update({
      "unique_id": f"{DEVICE_ID}_{object_id}",
      "availability_topic": T_STATUS,
      "device": device,
    })
    client.publish(f"homeassistant/{component}/{DEVICE_ID}/{object_id}/config",
                   json.dumps(config), retain=True)


# ---------- MQTT ----------
def on_connect(client, userdata, flags, reason_code, properties):
  if reason_code.is_failure:
    log(f"MQTT connect failed: {reason_code}")
    return
  log("MQTT connected")
  publish_discovery(client)
  client.subscribe([(T_PLAYING_SET, 0), (T_PAUSE_AWAY, 0), (T_RESUME_AWAY, 0),
                    (T_VOLUME_SET, 0), (T_SLEEP, 0)])
  client.publish(T_STATUS, "online", retain=True)
  publish_state(client)


def on_disconnect(client, userdata, flags, reason_code, properties):
  log(f"MQTT disconnected: {reason_code}")


def on_message(client, userdata, msg):
  global away_paused
  payload = msg.payload.decode(errors="replace")
  if msg.retain:
    return  # a stale command must not start or stop the music, or sleep the Mac
  if msg.topic == T_PLAYING_SET:
    log(f"Command: playing {payload}")
    media("play" if payload == "ON" else "pause")
  elif msg.topic == T_PAUSE_AWAY:
    with lock:
      away_paused = playing
      was_playing = playing
    log("Pause for Away: " + ("pausing" if was_playing else "nothing playing"))
    if was_playing:
      media("pause")
  elif msg.topic == T_RESUME_AWAY:
    with lock:
      resume = away_paused
      away_paused = False
    log("Resume from Away: " + ("resuming" if resume else "not paused by Away"))
    if resume:
      media("play")
  elif msg.topic == T_VOLUME_SET:
    try:
      level = max(0, min(100, round(float(payload))))
    except ValueError:
      return
    log(f"Command: volume {level}")
    osascript(f"set volume output volume {level}")
  elif msg.topic == T_SLEEP:
    log("Command: sleep")
    sleep_now()


# ---------- Volume ----------
def watch_volume(client):
  global volume
  while True:
    level = read_volume()
    with lock:
      changed = level != volume
      volume = level
    if changed and level is not None:
      client.publish(T_VOLUME, level, retain=True)
    time.sleep(VOLUME_POLL_S)


# ---------- Now Playing stream ----------
def watch(client):
  global playing, track, away_paused
  proc = subprocess.Popen([MEDIA_CONTROL, "stream", "--no-diff", "--debounce=200"],
                          stdout=subprocess.PIPE, text=True)
  for line in proc.stdout:
    try:
      event = json.loads(line)
    except ValueError:
      continue
    if event.get("type") != "data":
      continue
    info = event.get("payload") or {}
    now = bool(info.get("playing"))
    title = " - ".join(x for x in (info.get("artist"), info.get("title")) if x)
    if info.get("title") in IGNORED_TITLES:
      continue  # neither the track nor the playing state follows this media
    with lock:
      changed = now != playing or title != track
      if now and not playing:
        away_paused = False  # someone pressed play, so Away has nothing to resume
      playing, track = now, title
    if changed:
      log(f"{'Playing' if now else 'Paused'}: {title or '(nothing)'}")
      publish_state(client)
  return proc.wait()


def main():
  client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=DEVICE_ID)
  if MQTT_CFG.get("user"):
    client.username_pw_set(MQTT_CFG["user"], MQTT_CFG.get("password"))
  client.will_set(T_STATUS, "offline", retain=True)
  client.on_connect = on_connect
  client.on_disconnect = on_disconnect
  client.on_message = on_message
  client.reconnect_delay_set(1, 30)
  client.connect_async(MQTT_CFG["host"], MQTT_CFG.get("port", 1883), keepalive=30)
  client.loop_start()
  threading.Thread(target=watch_volume, args=(client,), daemon=True).start()

  log(f"Started as {DEVICE_ID}, using {MEDIA_CONTROL}")
  while True:
    code = watch(client)
    log(f"media-control stream exited ({code}), restarting in 5 s")
    time.sleep(5)


if __name__ == "__main__":
  try:
    main()
  except KeyboardInterrupt:
    sys.exit(0)
