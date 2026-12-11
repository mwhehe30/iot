from __future__ import annotations

import base64
import io
import json
import math
import os
import socket
import sqlite3
import struct
import subprocess
import threading
import time
import urllib.request
import uuid
import wave
from collections import deque
from datetime import datetime
from html import escape
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit

import paho.mqtt.client as mqtt
import streamlit as st
import streamlit.components.v1 as components

ROOT = Path(__file__).resolve().parent
DATABASE = ROOT / "alarm_devices.sqlite"
MQTT_HOST = os.getenv("MQTT_HOST", "broker.hivemq.com")
MQTT_PORT = int(os.getenv("MQTT_PORT", "1883"))
TOPIC_PREFIX = os.getenv("MQTT_TOPIC_PREFIX", "pb-a8d2f6c4917e/alarm/v1")
STALE_AFTER_SECONDS = 45

# ESP32-CAM melayani HTTP, bukan MQTT: kontrol & /status & /capture di port 80,
# stream MJPEG port 81 untuk web UI bawaan kamera, dan port 82 khusus untuk
# live stream dashboard Streamlit. Background thread hanya poll /status secara
# berkala agar tidak berebut framebuffer /capture dengan live stream port 82.
ENV_CAMERA_URL = os.getenv("CAMERA_URL", "").strip().rstrip("/")
# Fallback opsional via env (mis. CAMERA_FALLBACK_URL=http://192.168.1.50).
# IP hardcoded lama (192.168.137.45) sudah tidak dipakai: beda subnet, jadi
# setiap poll selalu berakhir timeout dan menutupi error sebenarnya.
DEFAULT_CAMERA_URL = os.getenv("CAMERA_FALLBACK_URL", "").strip().rstrip("/")
CAMERA_MDNS_HOST = "esp32cam.local"
CAMERA_STREAM_PORT = 82
# ESP32-CAM di sinyal lemah butuh 1-3 detik untuk handshake TCP (SYN retry),
# jadi 1.5 detik terlalu ketat dan selalu dilaporkan timeout.
CAMERA_STATUS_TIMEOUT = 5.0
CAMERA_SNAPSHOT_TIMEOUT = 8.0
CAMERA_DISCOVERY_POLL_SECONDS = 3.0
CAMERA_STATUS_POLL_SECONDS = 2.0
CAMERA_REFRESH_SECONDS = 2.0  # dipakai hanya untuk fallback snapshot
CAPTURE_DIR = ROOT / "captures"
# Indeks mengikuti enum framesize_t di esp32-camera (sensor.h), bukan urutan UI lama.
CAMERA_FRAME_DIMENSIONS: dict[int, tuple[int, int]] = {
    4: (240, 240),
    5: (320, 240),
    6: (400, 296),
    7: (480, 320),
    8: (640, 480),
    9: (800, 600),
    10: (1024, 768),
    11: (1280, 720),
    12: (1280, 1024),
    13: (1600, 1200),
}


class Ipv4MqttClient(mqtt.Client):
    """Client MQTT yang memaksa koneksi lewat IPv4.

    Di jaringan yang punya alamat IPv6 tetapi rute MQTT-nya rusak, TCP ke
    IPv6 tersambung lalu langsung di-reset saat handshake MQTT. Paho memakai
    alamat pertama dari getaddrinfo (sering IPv6) dan terus mengulang alamat
    itu, sehingga dashboard berhenti di "Menghubungkan" walau ESP32 (yang
    hanya memakai IPv4) tetap mengirim status ke broker. Client ini mencoba
    semua alamat IPv4 lebih dulu dan baru fallback ke perilaku default Paho.
    """

    def _create_socket_connection(self) -> socket.socket:
        try:
            addresses = socket.getaddrinfo(
                self._host, self._port, socket.AF_INET, socket.SOCK_STREAM
            )
        except OSError:
            return super()._create_socket_connection()

        last_error: OSError | None = None
        for _, socktype, protocol, _, sockaddr in addresses:
            sock = socket.socket(socket.AF_INET, socktype, protocol)
            sock.settimeout(getattr(self, "_connect_timeout", 5.0))
            try:
                sock.connect(sockaddr)
                return sock
            except OSError as error:
                last_error = error
                sock.close()

        if last_error is not None:
            raise last_error
        return super()._create_socket_connection()


class AlarmMonitor:
    def __init__(self) -> None:
        self.lock = threading.RLock()
        self.devices: dict[str, dict[str, Any]] = {}
        self.cameras: dict[str, dict[str, Any]] = {}
        self.last_http_snapshot_at = 0.0
        self.active_camera_url = ""
        self.camera_error = ""
        self.camera_stream_nonce = 0
        self._poll_wake = threading.Event()
        self._camera_poller_started = False
        self.events: deque[dict[str, Any]] = deque(maxlen=50)
        self.connected = False
        self.error = ""
        self.client: mqtt.Client | None = None

    def wake_camera_poller(self) -> None:
        wake = getattr(self, "_poll_wake", None)
        if wake is None:
            wake = threading.Event()
            self._poll_wake = wake
        wake.set()

    def trigger_camera_refresh(self) -> None:
        with self.lock:
            self.last_http_snapshot_at = 0.0
            self.camera_error = ""
            self.camera_stream_nonce = getattr(self, "camera_stream_nonce", 0) + 1
        self.wake_camera_poller()

    def reset_all(self) -> list[str]:
        with self.lock:
            active_online_ids = [
                device_id
                for device_id, device in self.devices.items()
                if device.get("reported_active", False)
                and device.get("online", False)
            ]
        silenced_ids: list[str] = []
        for device_id in active_online_ids:
            if publish_silence(self, device_id):
                silenced_ids.append(device_id)

        with self.lock:
            self.devices.clear()
            self.cameras.clear()
            self.events.clear()
            self.active_camera_url = ""
            self.camera_error = ""
            self.last_http_snapshot_at = 0.0
            self.camera_stream_nonce = getattr(self, "camera_stream_nonce", 0) + 1
        self.wake_camera_poller()
        return silenced_ids

    def on_connect(
        self,
        client: mqtt.Client,
        userdata: Any,
        flags: Any,
        reason_code: Any,
        properties: Any,
    ) -> None:
        if reason_code != 0:
            with self.lock:
                self.connected = False
                self.error = f"MQTT connect error: {reason_code}"
            return
        client.subscribe(f"{TOPIC_PREFIX}/+/state", qos=1)
        client.subscribe(f"{TOPIC_PREFIX}/+/availability", qos=1)
        # Kamera tidak lagi memakai MQTT; gambarnya diambil lewat HTTP.
        with self.lock:
            self.connected = True
            self.error = ""

    def on_message(
        self,
        client: mqtt.Client,
        userdata: Any,
        message: mqtt.MQTTMessage,
    ) -> None:
        prefix = f"{TOPIC_PREFIX}/"
        if not message.topic.startswith(prefix):
            return
        parts = message.topic[len(prefix) :].split("/")
        now = time.time()

        if len(parts) != 2:
            return
        device_id, suffix = parts
        if not message.payload:
            return

        if suffix == "availability":
            online = message.payload.decode("utf-8", errors="replace") == "online"
            with self.lock:
                device = self.devices.setdefault(device_id, {})
                device.update(device_id=device_id, online=online, seen_at=now)
            return

        try:
            payload = json.loads(message.payload.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            return

        reported_active = payload.get("active") is True
        source = str(payload.get("source", "none"))
        with self.lock:
            device = self.devices.setdefault(device_id, {})
            was_reported_active = device.get("reported_active", False)

            # Alarm dashboard bersifat "latching": sekali perangkat melaporkan
            # alarm aktif, status di dashboard TETAP aktif walaupun perangkat
            # kemudian melaporkan active=false (misalnya tombol fisik dilepas).
            # Status ini hanya boleh dimatikan lewat tombol di dashboard.
            if reported_active and not was_reported_active:
                device["active"] = True
                self.events.appendleft(
                    {
                        "device_id": device_id,
                        "active": True,
                        "source": source,
                        "time": datetime.now().astimezone(),
                    }
                )

            preserved_source = source
            if device.get("active", False) and source == "none":
                preserved_source = device.get("source", "none")

            device.update(
                device_id=device_id,
                reported_active=reported_active,
                silenced=payload.get("silenced") is True,
                source=preserved_source,
                online=True,
                seen_at=now,
                uptime_ms=payload.get("uptime_ms"),
            )

    def clear_alarm(self, device_id: str) -> bool:
        """Matikan alarm dashboard untuk satu perangkat (dipanggil dari tombol)."""
        with self.lock:
            device = self.devices.get(device_id)
            if not device or not device.get("active", False):
                return False
            device["active"] = False
            device["silenced"] = False
            if not device.get("reported_active", False):
                device["source"] = "none"
            self.events.appendleft(
                {
                    "device_id": device_id,
                    "active": False,
                    "source": "dashboard",
                    "time": datetime.now().astimezone(),
                }
            )
            return True

    def clear_alarms(self, device_ids: list[str] | set[str]) -> None:
        for device_id in list(device_ids):
            self.clear_alarm(device_id)


def normalize_camera_url(raw_url: str) -> str:
    url = raw_url.strip().rstrip("/")
    if not url:
        return ""
    if "://" not in url:
        url = f"http://{url}"
    return url


def resolve_mdns_camera_url() -> str | None:
    """Resolve esp32cam.local ke IPv4 lewat sistem atau avahi-resolve."""
    try:
        infos = socket.getaddrinfo(CAMERA_MDNS_HOST, 80, socket.AF_INET)
        if infos:
            return f"http://{infos[0][4][0]}"
    except OSError:
        pass

    try:
        result = subprocess.run(
            ["avahi-resolve", "-4", "-n", CAMERA_MDNS_HOST],
            capture_output=True,
            text=True,
            timeout=1.0,
            check=False,
        )
        if result.returncode == 0:
            parts = result.stdout.strip().split()
            if len(parts) >= 2:
                return f"http://{parts[1]}"
    except (OSError, subprocess.SubprocessError):
        pass
    return None


def get_camera_candidates() -> list[str]:
    """Urutan URL kamera yang dicoba oleh poller background."""
    override = normalize_camera_url(load_camera_url_override())
    if override:
        return [override]
    if ENV_CAMERA_URL:
        return [normalize_camera_url(ENV_CAMERA_URL)]

    candidates: list[str] = []
    mdns_ip_url = resolve_mdns_camera_url()
    # Kalau mDNS sudah memberi IP, jangan coba hostname lagi (usaha & timeout
    # dobel untuk perangkat yang sama).
    host_urls = [DEFAULT_CAMERA_URL] if mdns_ip_url else [
        f"http://{CAMERA_MDNS_HOST}",
        DEFAULT_CAMERA_URL,
    ]
    for url in (mdns_ip_url, *host_urls):
        if url and url not in candidates:
            candidates.append(url)
    return candidates


def fetch_camera_status(base_url: str) -> tuple[dict[str, Any] | None, str]:
    """Ambil /status dari ESP32-CAM. Kembalikan (payload, error_text)."""
    try:
        with urllib.request.urlopen(
            f"{base_url}/status", timeout=CAMERA_STATUS_TIMEOUT
        ) as response:
            payload = json.loads(response.read().decode("utf-8"))
    except (OSError, ValueError) as error:
        return None, str(error)
    if not isinstance(payload, dict):
        return None, "Respons /status bukan JSON object"
    return payload, ""


def fetch_camera_snapshot(base_url: str) -> tuple[bytes | None, str]:
    """Ambil satu JPEG dari /capture. Kembalikan (bytes, error_text)."""
    try:
        with urllib.request.urlopen(
            f"{base_url}/capture", timeout=CAMERA_SNAPSHOT_TIMEOUT
        ) as response:
            data = response.read()
    except OSError as error:
        return None, str(error)
    if len(data) < 4 or data[:2] != b"\xff\xd8":
        return None, "Respons /capture bukan JPEG valid"
    return data, ""


def save_camera_capture(camera_id: str, base_url: str) -> tuple[Path | None, str]:
    """Ambil /capture kamera lalu simpan JPEG-nya ke folder captures/."""
    data, error = fetch_camera_snapshot(base_url)
    if data is None:
        return None, error
    CAPTURE_DIR.mkdir(parents=True, exist_ok=True)
    safe_id = "".join(
        char if char.isalnum() or char in "-_" else "_" for char in camera_id
    ) or "camera"
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    path = CAPTURE_DIR / f"{safe_id}_{stamp}.jpg"
    try:
        path.write_bytes(data)
    except OSError as write_error:
        return None, str(write_error)
    return path, ""


def refresh_http_camera(
    monitor: AlarmMonitor,
    now: float,
    *,
    force: bool = False,
) -> str | None:
    """Poll /status ESP32-CAM secara adaptif; stream video langsung lewat browser (:82/stream)."""
    with monitor.lock:
        has_online_camera = any(
            camera.get("online", False) for camera in monitor.cameras.values()
        )
        known_url = getattr(monitor, "active_camera_url", "")
        last_poll_at = monitor.last_http_snapshot_at

    poll_interval = (
        CAMERA_STATUS_POLL_SECONDS
        if has_online_camera
        else CAMERA_DISCOVERY_POLL_SECONDS
    )
    if not force and (now - last_poll_at < poll_interval):
        return None

    candidates: list[str] = []
    if known_url and not load_camera_url_override():
        candidates.append(known_url)
    for url in get_camera_candidates():
        if url and url not in candidates:
            candidates.append(url)

    status: dict[str, Any] | None = None
    active_url = ""
    last_error = ""

    for candidate in candidates:
        status, last_error = fetch_camera_status(candidate)
        if status is not None:
            active_url = candidate
            break

    with monitor.lock:
        monitor.last_http_snapshot_at = time.time()

    if status is None:
        with monitor.lock:
            monitor.active_camera_url = ""
            monitor.camera_error = last_error or "Kamera tidak menjawab"
        return None

    camera_id = str(status.get("camera_id") or "ESP32-CAM")
    # Mode lama sebelumnya mengambil /capture ke Python setiap CAMERA_REFRESH_SECONDS;
    # sekarang browser menarik MJPEG :82/stream langsung agar jauh lebih lancar
    # dan tidak berebut framebuffer kamera. fetch_camera_snapshot tetap disimpan
    # sebagai helper cadangan bila diperlukan.
    with monitor.lock:
        monitor.active_camera_url = active_url
        monitor.camera_error = ""
        camera = monitor.cameras.setdefault(camera_id, {})
        prev_info = camera.get("info") or {}
        prev_framesize = prev_info.get("framesize")
        new_framesize = status.get("framesize")
        if prev_info and new_framesize != prev_framesize:
            monitor.camera_stream_nonce = (
                getattr(monitor, "camera_stream_nonce", 0) + 1
            )
        camera.update(
            camera_id=camera_id,
            online=True,
            seen_at=time.time(),
            info=status,
            base_url=active_url,
        )
    return camera_id


def ensure_camera_poller(monitor: AlarmMonitor) -> None:
    """Pastikan thread polling kamera HTTP berjalan sekali per monitor."""
    with monitor.lock:
        if not getattr(monitor, "_reset_devices_v2", False):
            monitor.devices.clear()
            monitor.events.clear()
            monitor._reset_devices_v2 = True
        if getattr(monitor, "_poll_wake", None) is None:
            monitor._poll_wake = threading.Event()
        if getattr(monitor, "_camera_poller_started", False):
            return
        monitor._camera_poller_started = True
        poll_wake = monitor._poll_wake

    def _poll_loop() -> None:
        force_next = True
        while True:
            try:
                refresh_http_camera(monitor, time.time(), force=force_next)
            except Exception as error:  # pragma: no cover - jaga thread tetap hidup
                with monitor.lock:
                    monitor.camera_error = str(error)
            woken = poll_wake.wait(timeout=0.5)
            if woken:
                poll_wake.clear()
            force_next = woken

    thread = threading.Thread(target=_poll_loop, name="camera-poller", daemon=True)
    thread.start()


def init_database() -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute(
            "CREATE TABLE IF NOT EXISTS devices ("
            "device_id TEXT PRIMARY KEY, label TEXT NOT NULL DEFAULT '', "
            "paired INTEGER NOT NULL DEFAULT 1)"
        )
        columns = {row[1] for row in connection.execute("PRAGMA table_info(devices)")}
        if "paired" not in columns:
            connection.execute(
                "ALTER TABLE devices ADD COLUMN paired INTEGER NOT NULL DEFAULT 1"
            )
        connection.execute(
            "CREATE TABLE IF NOT EXISTS camera_links ("
            "device_id TEXT PRIMARY KEY, camera_id TEXT NOT NULL, "
            "updated_at INTEGER NOT NULL)"
        )
        connection.execute(
            "CREATE TABLE IF NOT EXISTS app_settings ("
            "key TEXT PRIMARY KEY, value TEXT NOT NULL)"
        )


def load_camera_url_override() -> str:
    with sqlite3.connect(DATABASE) as connection:
        row = connection.execute(
            "SELECT value FROM app_settings WHERE key='camera_url'"
        ).fetchone()
    return row[0] if row else ""


def save_camera_url_override(url: str) -> None:
    cleaned = normalize_camera_url(url)
    with sqlite3.connect(DATABASE) as connection:
        if not cleaned:
            connection.execute("DELETE FROM app_settings WHERE key='camera_url'")
        else:
            connection.execute(
                "INSERT INTO app_settings(key, value) VALUES('camera_url', ?) "
                "ON CONFLICT(key) DO UPDATE SET value=excluded.value",
                (cleaned,),
            )


def load_device_settings() -> dict[str, dict[str, Any]]:
    with sqlite3.connect(DATABASE) as connection:
        rows = connection.execute(
            "SELECT device_id, label, paired FROM devices"
        ).fetchall()
    return {
        device_id: {"label": label, "paired": bool(paired)}
        for device_id, label, paired in rows
    }


def save_label(device_id: str, label: str) -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute(
            "INSERT INTO devices(device_id, label, paired) VALUES(?, ?, 1) "
            "ON CONFLICT(device_id) DO UPDATE SET label=excluded.label, paired=1",
            (device_id, label.strip()),
        )


def set_paired(device_id: str, paired: bool) -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute(
            "INSERT INTO devices(device_id, label, paired) VALUES(?, '', ?) "
            "ON CONFLICT(device_id) DO UPDATE SET paired=excluded.paired, "
            "label=CASE WHEN excluded.paired=0 THEN '' ELSE devices.label END",
            (device_id, int(paired)),
        )


def load_camera_links() -> dict[str, str]:
    """Pasangan device_id -> camera_id disimpan lokal di SQLite."""
    with sqlite3.connect(DATABASE) as connection:
        rows = connection.execute(
            "SELECT device_id, camera_id FROM camera_links"
        ).fetchall()
    return {device_id: camera_id for device_id, camera_id in rows}


def save_camera_link(device_id: str, camera_id: str) -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute(
            "INSERT INTO camera_links(device_id, camera_id, updated_at) "
            "VALUES(?, ?, ?) "
            "ON CONFLICT(device_id) DO UPDATE SET "
            "camera_id=excluded.camera_id, updated_at=excluded.updated_at",
            (device_id, camera_id, int(time.time())),
        )


def clear_camera_link(device_id: str) -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute(
            "DELETE FROM camera_links WHERE device_id=?", (device_id,)
        )


def reset_database() -> None:
    with sqlite3.connect(DATABASE) as connection:
        connection.execute("DELETE FROM devices")
        connection.execute("DELETE FROM camera_links")
        connection.execute("DELETE FROM app_settings")


def publish_silence(monitor: AlarmMonitor, device_id: str) -> bool:
    if monitor.client is None or not monitor.connected:
        return False
    topic = f"{TOPIC_PREFIX}/{device_id}/command"
    result = monitor.client.publish(topic, payload="silence", qos=1, retain=False)
    return result.rc == mqtt.MQTT_ERR_SUCCESS


@st.cache_resource
def get_monitor() -> AlarmMonitor:
    monitor = AlarmMonitor()
    client = Ipv4MqttClient(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=f"dashboard-{uuid.uuid4().hex[:12]}",
        protocol=mqtt.MQTTv311,
    )
    client.on_connect = monitor.on_connect
    client.on_message = monitor.on_message
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    monitor.client = client
    try:
        client.connect_async(MQTT_HOST, MQTT_PORT, keepalive=30)
        client.loop_start()
    except (OSError, ValueError) as error:
        monitor.error = str(error)
    return monitor


@st.cache_data(show_spinner=False)
def alarm_siren_wav() -> bytes:
    """Buat nada sirene yang mulus saat diulang (loop)."""
    sample_rate = 22050
    duration = 1.0
    total = int(sample_rate * duration)
    frames = bytearray()
    for index in range(total):
        t = index / sample_rate
        # Frekuensi 700 Hz -> 1300 Hz dengan jumlah siklus bulat,
        # jadi tidak ada bunyi "klik" saat file diulang.
        phase = 2 * math.pi * (700 * t + 300 * t * t)
        sample = 0.32 * math.sin(phase) + 0.10 * math.sin(2 * phase)
        value = int(max(-1.0, min(1.0, sample)) * 32767)
        frames += struct.pack("<h", value)

    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(sample_rate)
        wav.writeframes(bytes(frames))
    return buffer.getvalue()


SOUND_UNLOCKED_KEY = "alarm_sound_unlocked"
SOUND_PROMPT_DISMISSED_KEY = "alarm_sound_prompt_dismissed"


def sound_is_unlocked() -> bool:
    """True kalau user sudah memberi gesture yang membuka izin autoplay."""
    return bool(st.session_state.get(SOUND_UNLOCKED_KEY, False))


def sound_prompt_is_dismissed() -> bool:
    """True kalau user memilih "Nanti saja" pada modal aktivasi suara."""
    return bool(st.session_state.get(SOUND_PROMPT_DISMISSED_KEY, False))


@st.dialog("Aktifkan suara alarm", icon="🔊", dismissible=False)
def activate_sound_dialog() -> None:
    """
    Modal sekali klik untuk membuka izin autoplay browser.

    Browser memblokir audio yang berbunyi tanpa interaksi user. Klik tombol di
    modal ini dihitung sebagai gesture, jadi setelahnya sirene alarm boleh
    diputar otomatis (autoplay) tanpa perlu klik di halaman lagi.
    """
    st.write(
        "Browser memblokir suara sampai ada klik dari kamu. Tekan "
        "**Aktifkan suara** sekali, lalu sirene alarm bisa berbunyi otomatis "
        "tanpa klik lagi."
    )
    st.caption(
        "Cukup sekali per tab. Buzzer di perangkat tetap berjalan seperti biasa."
    )
    if st.button(
        "Aktifkan suara",
        key="enable-alarm-sound",
        type="primary",
        use_container_width=True,
    ):
        st.session_state[SOUND_UNLOCKED_KEY] = True
        st.session_state[SOUND_PROMPT_DISMISSED_KEY] = False
        st.rerun()
    if st.button(
        "Nanti saja",
        key="dismiss-sound-prompt",
        use_container_width=True,
    ):
        st.session_state[SOUND_PROMPT_DISMISSED_KEY] = True
        st.rerun()


def maybe_show_sound_dialog() -> None:
    """Tampilkan modal aktivasi suara saat halaman dibuka / belum diaktifkan."""
    if sound_is_unlocked() or sound_prompt_is_dismissed():
        return
    activate_sound_dialog()


def request_sound_activation() -> None:
    """Buka lagi modal aktivasi suara (mis. setelah user memilih "Nanti saja")."""
    st.session_state[SOUND_PROMPT_DISMISSED_KEY] = False
    st.rerun(scope="app")


def render_audio_control(
    sound_active: bool,
    active_device_ids: list[str],
    monitor: AlarmMonitor,
) -> None:
    """
    Suara alarm dashboard otomatis.

    - User mengaktifkan suara lewat modal "Aktifkan suara alarm". Klik itu
      membuka izin autoplay browser, jadi alarm berikutnya langsung berbunyi.
    - Saat alarm aktif, audio sirene diputar otomatis (autoplay + loop).
    - Saat alarm berbunyi, "Matikan alarm dashboard" mematikan alarm dashboard
      (suara + status) untuk alarm yang sedang aktif. Bukan mute: kejadian
      alarm baru tetap berbunyi.
    """
    if not sound_is_unlocked():
        if sound_active:
            st.warning("Alarm aktif, tetapi suara dashboard belum diaktifkan.")
        else:
            st.caption("Suara alarm belum diaktifkan.")
        if st.button(
            "Aktifkan suara",
            key="open-sound-activation",
            help="Browser butuh satu klik sebelum boleh memutar suara otomatis.",
        ):
            request_sound_activation()
        return

    if sound_active:
        audio_col, stop_col = st.columns([0.72, 0.28])
        with audio_col:
            st.audio(
                alarm_siren_wav(),
                format="audio/wav",
                autoplay=True,
                loop=True,
            )
        with stop_col:
            if st.button(
                "Matikan alarm dashboard",
                key="stop-dashboard-audio",
                type="primary",
                help=(
                    "Mematikan alarm di dashboard. Buzzer perangkat tidak "
                    "terpengaruh. Alarm baru tetap berbunyi."
                ),
                use_container_width=True,
            ):
                monitor.clear_alarms(active_device_ids)
                st.rerun()
        st.caption(
            "Alarm dashboard berbunyi otomatis. Tekan tombol untuk mematikannya."
        )
    else:
        st.caption("Suara alarm otomatis aktif, menunggu pemicu.")


def format_device_camera_label(
    device_id: str,
    camera_id: str,
    labels: dict[str, str],
) -> tuple[str, str]:
    """Bangun judul dan subjudul ringkas untuk kamera yang terkait ke satu tombol."""
    room_label = labels.get(device_id, "").strip()
    if room_label:
        return room_label, f"Tombol {device_id}"
    return f"Tombol {device_id}", camera_id


def describe_camera_target(
    camera_id: str,
    camera_links: dict[str, str],
    labels: dict[str, str],
) -> tuple[str, str]:
    """Ringkas ruang atau tombol yang terhubung ke kamera untuk overlay kartu."""
    linked_device_ids = [
        device_id
        for device_id, linked_camera in sorted(camera_links.items())
        if linked_camera == camera_id
    ]
    if not linked_device_ids:
        return "Belum terhubung ke tombol", camera_id
    if len(linked_device_ids) == 1:
        return format_device_camera_label(linked_device_ids[0], camera_id, labels)

    targets = ", ".join(
        labels.get(device_id, "").strip() or device_id
        for device_id in linked_device_ids
    )
    return targets, camera_id


def build_camera_stream_urls(base_url: str, info: dict[str, Any]) -> tuple[str, str]:
    """Bangun URL stream (:82/stream) dan snapshot (/capture) langsung untuk browser."""
    parsed = urlsplit(base_url)
    scheme = parsed.scheme or "http"
    host = parsed.hostname or CAMERA_MDNS_HOST
    ip_value = str(info.get("ip") or "").strip()
    if host == CAMERA_MDNS_HOST and ip_value and ip_value != "0.0.0.0":
        host = ip_value
    port_part = f":{parsed.port}" if parsed.port else ""
    stream_url = f"{scheme}://{host}:{CAMERA_STREAM_PORT}/stream"
    capture_url = f"{scheme}://{host}{port_part}/capture"
    return stream_url, capture_url


def get_camera_dimensions(info: dict[str, Any]) -> tuple[int, int]:
    """Ambil ukuran pixel asli kamera dari field framesize pada /status."""
    raw_framesize = info.get("framesize")
    if isinstance(raw_framesize, int):
        return CAMERA_FRAME_DIMENSIONS.get(raw_framesize, (640, 480))
    return (640, 480)


def render_camera_view(
    title: str,
    subtitle: str,
    camera_id: str,
    camera: dict[str, Any] | None,
    camera_url: str,
    *,
    alarm_active: bool = True,
    use_stream: bool = True,
    stream_nonce: int = 0,
) -> None:
    """Tampilkan live stream MJPEG (:82/stream) sesuai resolusi asli kamera."""
    safe_title = escape(title or camera_id)
    safe_subtitle = escape(subtitle or camera_id)
    effective_url = (camera or {}).get("base_url") or camera_url or f"http://{CAMERA_MDNS_HOST}"

    if not camera or not camera.get("online", False):
        st.warning(
            f"Kamera `{camera_id}` (**{safe_title}**) belum terhubung. "
            "Pastikan ESP32-CAM menyala dan berada di Wi-Fi yang sama."
        )
        return

    info = camera.get("info") or {}
    stream_url, capture_url = build_camera_stream_urls(effective_url, info)
    frame_w, frame_h = get_camera_dimensions(info)
    raw_framesize = info.get("framesize")
    framesize_token = raw_framesize if isinstance(raw_framesize, int) else -1
    rssi = info.get("rssi")
    fps = info.get("fps")
    rssi_text = f" · RSSI {rssi} dBm" if rssi is not None else ""
    fps_text = f" · {fps} FPS" if fps else ""

    if alarm_active:
        border_color = "#dc2626"
        glow_color = "rgba(220,38,38,.18)"
        tint_top = "rgba(127,29,29,.12)"
        badge_bg = "#dc2626"
        badge_text = "ALARM"
    else:
        border_color = "#334155"
        glow_color = "rgba(15,23,42,.15)"
        tint_top = "rgba(15,23,42,.08)"
        badge_bg = "#0f766e"
        badge_text = "SIAGA"

    stream_base_params = f"{stream_url}?fs={framesize_token}&v={stream_nonce}"
    mode_label = "Live" if use_stream else "Snapshot"
    stream_js = json.dumps(stream_base_params)
    capture_js = json.dumps(capture_url)
    use_stream_js = "true" if use_stream else "false"

    # Catatan: Jangan masukkan data yang berubah tiap detik (jam/FPS/RSSI) ke HTML
    # iframe agar Streamlit tidak me-reload srcdoc dan memutus koneksi stream tiap 1 detik.
    html = f"""<!doctype html>
<html>
<head>
<meta charset="utf-8">
<style>
  html, body {{
    margin: 0;
    padding: 0;
    background: transparent;
    overflow: hidden;
    font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
  }}
  .wrap {{
    padding: 4px;
    width: 100%;
    height: 100%;
    box-sizing: border-box;
  }}
  .card {{
    position: relative;
    width: 100%;
    height: 100%;
    box-sizing: border-box;
    overflow: hidden;
    border-radius: 16px;
    border: 3px solid {border_color};
    box-shadow: 0 0 0 4px {glow_color};
    background: #111;
  }}
  .card img {{
    display: block;
    width: 100%;
    height: 100%;
    object-fit: contain;
    background: #111;
  }}
  .grad {{
    position: absolute;
    inset: 0;
    pointer-events: none;
    background: linear-gradient(180deg, {tint_top} 0%,
                rgba(0,0,0,0) 35%, rgba(0,0,0,.8) 100%);
  }}
  .badge {{
    position: absolute;
    top: 10px;
    left: 10px;
    background: {badge_bg};
    color: #fff;
    padding: 4px 10px;
    border-radius: 6px;
    font-weight: 700;
    font-size: 12px;
    letter-spacing: .1em;
    pointer-events: none;
  }}
  .meta {{
    position: absolute;
    bottom: 0;
    left: 0;
    right: 0;
    padding: 10px 14px;
    color: #fff;
    pointer-events: none;
  }}
  .title {{
    font-weight: 700;
    font-size: 15px;
    line-height: 1.25;
  }}
  .sub {{
    font-size: 12.5px;
    opacity: .88;
    line-height: 1.3;
  }}
</style>
</head>
<body>
  <div class="wrap">
    <div class="card">
      <img id="cam-feed" alt="Live stream kamera" />
      <div class="grad"></div>
      <div class="badge">{badge_text}</div>
      <div class="meta">
        <div class="title">{safe_title}</div>
        <div class="sub">{safe_subtitle} &middot; <span id="mode-text">{mode_label}</span></div>
      </div>
    </div>
  </div>
<script>
(function() {{
  const img = document.getElementById("cam-feed");
  const modeText = document.getElementById("mode-text");
  const streamUrl = {stream_js};
  const captureUrl = {capture_js};
  const preferStream = {use_stream_js};
  let fallbackTimer = null;
  let retryTimer = null;
  let connectWatchdog = null;
  let streamLoaded = false;
  let fallbackActive = false;

  function clearTimers() {{
    fallbackActive = false;
    if (fallbackTimer) {{
      clearTimeout(fallbackTimer);
      fallbackTimer = null;
    }}
    if (retryTimer) {{
      clearTimeout(retryTimer);
      retryTimer = null;
    }}
    if (connectWatchdog) {{
      clearTimeout(connectWatchdog);
      connectWatchdog = null;
    }}
  }}

  function connectStream() {{
    if (!preferStream) return;
    clearTimers();
    streamLoaded = false;
    modeText.textContent = "Menghubungkan...";
    img.src = streamUrl + "&t=" + Date.now();
    // Beri waktu lebih longgar: di sinyal lemah frame pertama MJPEG bisa
    // datang >2.5 detik, dan fallback snapshot tiap 1 detik malah membanjiri
    // kamera sampai semua socket-nya habis.
    connectWatchdog = setTimeout(() => {{
      connectWatchdog = null;
      if (!streamLoaded) {{
        startSnapshotFallback();
      }}
    }}, 6000);
  }}

  function snapshotTick() {{
    fallbackTimer = null;
    if (!fallbackActive) return;
    img.src = captureUrl + "?t=" + Date.now();
    // Jaring pengaman kalau load/error tidak pernah datang. Pakai setTimeout
    // (bukan setInterval) supaya request baru tidak membatalkan /capture yang
    // masih berjalan di kamera yang lambat.
    fallbackTimer = setTimeout(() => {{
      if (fallbackActive) snapshotTick();
    }}, 7000);
  }}

  function scheduleSnapshot(delay) {{
    if (fallbackTimer) clearTimeout(fallbackTimer);
    fallbackTimer = setTimeout(snapshotTick, delay);
  }}

  function startSnapshotFallback() {{
    if (fallbackActive) return;
    fallbackActive = true;
    modeText.textContent = "Snapshot";
    snapshotTick();
    if (preferStream && !retryTimer) {{
      // Coba lagi stream setelah jeda, jangan tiap 2 detik: percobaan yang
      // terlalu sering membuat iframe terus membuka koneksi baru ke kamera.
      retryTimer = setTimeout(() => {{
        retryTimer = null;
        connectStream();
      }}, 10000);
    }}
  }}

  img.addEventListener("load", () => {{
    if (img.src.indexOf(":{CAMERA_STREAM_PORT}/stream") !== -1) {{
      streamLoaded = true;
      modeText.textContent = "Live";
      clearTimers();
    }} else if (fallbackActive) {{
      // Snapshot berhasil: jadwalkan yang berikutnya setelah request ini
      // selesai, supaya /capture tidak saling membatalkan.
      scheduleSnapshot(1500);
    }}
  }});

  img.addEventListener("error", () => {{
    streamLoaded = false;
    if (connectWatchdog) {{
      clearTimeout(connectWatchdog);
      connectWatchdog = null;
    }}
    if (fallbackActive) {{
      scheduleSnapshot(2000);
    }} else {{
      startSnapshotFallback();
    }}
  }});

  window.addEventListener("pagehide", () => {{
    clearTimers();
    img.src = "";
  }});

  if (preferStream) {{
    connectStream();
  }} else {{
    startSnapshotFallback();
  }}
}})();
</script>
</body>
</html>"""

    # +14 px untuk 3px border kiri/kanan + 4px padding glow agar tidak terpotong iframe.
    components.html(html, width=frame_w + 14, height=frame_h + 14, scrolling=False)
    st.caption(
        f"{camera_id} ({frame_w}×{frame_h}) · {stream_url}{fps_text}{rssi_text}"
    )

    # Capture per kamera: satu JPEG dari /capture, disimpan ke captures/ lalu
    # bisa diunduh. State disimpan per kamera agar tetap tampil saat fragment rerun.
    capture_key = f"capture-{camera_id}-{abs(hash((title, subtitle))) % 100000}"
    capture_col, download_col = st.columns([1, 1])
    with capture_col:
        take_photo = st.button(
            "Ambil foto",
            key=f"{capture_key}-button",
            icon=":material/photo_camera:",
            help=f"Ambil screenshot dari {camera_id} dan simpan ke folder captures/.",
        )
    if take_photo:
        with st.spinner("Mengambil foto..."):
            saved_path, save_error = save_camera_capture(camera_id, effective_url)
        if saved_path is not None:
            st.session_state[capture_key] = str(saved_path)
            st.session_state.pop(f"{capture_key}-error", None)
        else:
            st.session_state[f"{capture_key}-error"] = save_error
    if st.session_state.get(f"{capture_key}-error"):
        st.error(
            f"Gagal mengambil foto {camera_id}: "
            f"{st.session_state[f'{capture_key}-error']}"
        )
    saved_capture = st.session_state.get(capture_key)
    if saved_capture:
        saved_file = Path(saved_capture)
        if saved_file.exists():
            try:
                st.image(saved_file, caption=f"Foto {camera_id} · {saved_file.name}")
            except OSError:
                st.caption(
                    f"Pratinjau tidak tersedia untuk {saved_file.name}; "
                    "file tetap bisa diunduh."
                )
            with download_col:
                st.download_button(
                    "Unduh foto",
                    data=saved_file.read_bytes(),
                    file_name=saved_file.name,
                    mime="image/jpeg",
                    key=f"{capture_key}-download",
                )
        else:
            st.session_state.pop(capture_key, None)


def render_dashboard() -> None:
    monitor = get_monitor()
    ensure_camera_poller(monitor)
    settings_by_id = load_device_settings()
    labels = {
        device_id: settings["label"]
        for device_id, settings in settings_by_id.items()
        if settings["paired"]
    }
    camera_links = load_camera_links()
    with monitor.lock:
        devices = [dict(device) for device in monitor.devices.values()]
        cameras = {
            camera_id: dict(camera)
            for camera_id, camera in monitor.cameras.items()
        }
        events = list(monitor.events)
        mqtt_connected = monitor.connected
        mqtt_error = monitor.error
        active_camera_url = getattr(monitor, "active_camera_url", "")
        camera_error = getattr(monitor, "camera_error", "")
        stream_nonce = getattr(monitor, "camera_stream_nonce", 0)

    now = time.time()
    for device in devices:
        if now - device.get("seen_at", 0) > STALE_AFTER_SECONDS:
            device["online"] = False
    for camera in cameras.values():
        if now - camera.get("seen_at", 0) > STALE_AFTER_SECONDS:
            camera["online"] = False

    online_camera_ids = [
        camera_id
        for camera_id, camera in sorted(cameras.items())
        if camera.get("online", False)
    ]
    fallback_camera_id = online_camera_ids[0] if online_camera_ids else None

    devices.sort(key=lambda item: (not item.get("active", False), item["device_id"]))
    active_devices = [device for device in devices if device.get("active", False)]
    audible_devices = [
        device
        for device in active_devices
        if device.get("online", False) and not device.get("silenced", False)
    ]
    # Alarm dashboard hanya dimatikan lewat tombol. Pelepasan tombol fisik
    # (reported_active=false) tidak mengubah status active yang sudah latch.
    sound_active = bool(audible_devices)
    active_device_ids = [device["device_id"] for device in active_devices]

    # Tentukan kamera tiap perangkat aktif. Kalau pairing di SQLite menunjuk
    # kamera lama yang offline sedangkan ada kamera HTTP yang sedang online,
    # otomatis pakai kamera online agar gambar tetap muncul.
    camera_pairs: list[tuple[dict[str, Any], str]] = []
    for device in active_devices:
        linked_camera_id = camera_links.get(device["device_id"])
        if linked_camera_id and (
            cameras.get(linked_camera_id, {}).get("online", False)
            or not fallback_camera_id
        ):
            camera_id = linked_camera_id
        else:
            camera_id = fallback_camera_id
        if not camera_id:
            continue
        camera_pairs.append((device, camera_id))

    with st.container():
        header_col, action_col = st.columns([0.66, 0.34])
        with header_col:
            st.title("Alarm Ruang Keamanan")
            status_text = "Terhubung" if mqtt_connected else "Menghubungkan"
            st.caption(f"MQTT: {status_text} - {MQTT_HOST}:{MQTT_PORT}")
        with action_col:
            refresh_col, reset_col = st.columns(2)
            with refresh_col:
                if st.button(
                    "Refresh kamera",
                    key="refresh-camera-button",
                    use_container_width=True,
                    help="Scan ulang ESP32-CAM dan segarkan tampilan live stream.",
                ):
                    monitor.trigger_camera_refresh()
                    st.session_state["dashboard_flash"] = (
                        "Memindai ulang kamera dan menyegarkan stream..."
                    )
                    st.rerun()
            with reset_col:
                if st.button(
                    "Reset semua",
                    key="reset-all-button",
                    use_container_width=True,
                    help=(
                        "Reset semua status alarm, daftar perangkat, label lokasi, "
                        "pairing kamera, cache kamera, dan riwayat aktivitas."
                    ),
                ):
                    silenced_ids = monitor.reset_all()
                    reset_database()
                    for key in list(st.session_state.keys()):
                        if str(key).startswith("edit-label-"):
                            del st.session_state[key]
                    extra = (
                        f" ({len(silenced_ids)} perangkat aktif diredam)"
                        if silenced_ids
                        else ""
                    )
                    st.session_state["dashboard_flash"] = (
                        "Semua status perangkat, label, pairing, kamera, dan "
                        f"riwayat berhasil direset{extra}."
                    )
                    st.rerun()
        if mqtt_error:
            st.warning(mqtt_error)
        st.info(
            "Mode prototipe memakai broker MQTT publik. Jangan kirim data pribadi atau rahasia melalui broker ini."
        )
        flash = st.session_state.pop("dashboard_flash", None)
        if flash:
            st.success(flash)

        render_audio_control(sound_active, active_device_ids, monitor)
        if active_devices:
            labels_text = ", ".join(
                labels.get(device["device_id"]) or device["device_id"]
                for device in active_devices
            )
            st.error(f"ALARM AKTIF - {labels_text}")
        else:
            st.success("Sistem siaga")

    streamed_camera_ids: set[str] = set()
    with st.container():
        if camera_pairs:
            st.subheader("Kamera alarm")
            camera_columns = st.columns(min(2, len(camera_pairs)))
            for index, (device, camera_id) in enumerate(camera_pairs):
                device_id = device["device_id"]
                camera_title, camera_subtitle = format_device_camera_label(
                    device_id, camera_id, labels
                )
                should_stream = camera_id not in streamed_camera_ids
                if should_stream:
                    streamed_camera_ids.add(camera_id)
                with camera_columns[index % len(camera_columns)]:
                    render_camera_view(
                        camera_title,
                        camera_subtitle,
                        camera_id,
                        cameras.get(camera_id),
                        active_camera_url,
                        alarm_active=True,
                        use_stream=should_stream,
                        stream_nonce=stream_nonce,
                    )

    first, second = st.columns(2)
    first.metric("Perangkat terdeteksi", len(devices))
    second.metric("Alarm aktif", len(active_devices))

    st.subheader("Perangkat")
    if not devices:
        st.write("Belum ada perangkat. Perangkat akan muncul otomatis setelah mengirim status MQTT.")
    columns = st.columns(3)
    for index, device in enumerate(devices):
        device_id = device["device_id"]
        settings = settings_by_id.get(device_id, {"label": "", "paired": True})
        paired = settings["paired"]
        label = settings["label"] if paired else ""
        title = label or ("Belum diberi label" if paired else "Belum dipasangkan")
        device_state = "ALARM" if device.get("active", False) else "Siaga"
        if device.get("active", False) and device.get("silenced", False):
            device_state = "Diredam"
        if not device.get("online", False):
            device_state = "Offline"

        with columns[index % len(columns)].container(border=True):
            edit_key = f"edit-label-{device_id}"
            name_col, edit_col = st.columns([0.84, 0.16])
            with name_col:
                st.markdown(f"**{title}**")
            with edit_col:
                if paired and st.button(
                    "",
                    key=f"edit-label-button-{device_id}",
                    icon=":material/edit:",
                    help="Edit label lokasi",
                ):
                    st.session_state[edit_key] = True

            st.markdown(f"**{device_state}**")
            st.caption(f"ID: `{device_id}`")
            st.caption(f"Sumber alarm: {device.get('source', 'unknown')}")
            seen_at = datetime.fromtimestamp(device.get("seen_at", now)).astimezone()
            st.caption(f"Terakhir terlihat {seen_at.strftime('%H:%M:%S')}")

            if st.button(
                "Matikan alarm",
                key=f"silence-{device_id}",
                disabled=not device.get("active", False),
                help=(
                    "Mematikan alarm perangkat ini di dashboard. Jika perangkat "
                    "masih aktif, perintah silence juga dikirim ke buzzer."
                ),
                use_container_width=True,
            ):
                if (
                    device.get("reported_active", False)
                    and device.get("online", False)
                    and mqtt_connected
                ):
                    publish_silence(monitor, device_id)
                monitor.clear_alarm(device_id)
                st.session_state["dashboard_flash"] = (
                    f"Alarm {title} dimatikan di dashboard."
                )
                st.rerun()

            if paired:
                if st.button(
                    "Unpair",
                    key=f"unpair-{device_id}",
                    help="Hapus label dan status pasangan dari dashboard",
                    use_container_width=True,
                ):
                    set_paired(device_id, False)
                    st.session_state[edit_key] = False
                    st.rerun()
            elif st.button(
                "Pasangkan",
                key=f"pair-{device_id}",
                help="Pasangkan kembali modul ini ke dashboard",
                use_container_width=True,
            ):
                set_paired(device_id, True)
                st.rerun()

            with st.expander("Kamera"):
                camera_ids = sorted(cameras)
                current_camera = camera_links.get(device_id)
                if not camera_ids:
                    st.caption("Belum ada kamera terdeteksi.")
                    st.caption(
                        f"Pastikan ESP32-CAM menyala dan bisa diakses di "
                        f"{active_camera_url or f'http://{CAMERA_MDNS_HOST}'}."
                    )
                else:
                    camera_options = ["(tanpa kamera)"] + camera_ids
                    camera_index = (
                        camera_options.index(current_camera)
                        if current_camera in camera_ids
                        else 0
                    )
                    selected_camera = st.selectbox(
                        "Kamera untuk perangkat ini",
                        camera_options,
                        index=camera_index,
                        key=f"camera-select-{device_id}",
                    )
                    save_camera_col, clear_camera_col = st.columns(2)
                    with save_camera_col:
                        if st.button(
                            "Simpan kamera",
                            key=f"camera-save-{device_id}",
                            use_container_width=True,
                        ):
                            if selected_camera == "(tanpa kamera)":
                                clear_camera_link(device_id)
                            else:
                                save_camera_link(device_id, selected_camera)
                            st.rerun()
                    with clear_camera_col:
                        if st.button(
                            "Lepas",
                            key=f"camera-clear-{device_id}",
                            disabled=current_camera is None,
                            use_container_width=True,
                        ):
                            clear_camera_link(device_id)
                            st.rerun()
                    if current_camera:
                        linked_camera = cameras.get(current_camera, {})
                        camera_state = (
                            "online"
                            if linked_camera.get("online", False)
                            else "offline"
                        )
                        st.caption(
                            f"Terpasang: `{current_camera}` ({camera_state})"
                        )

            if paired and st.session_state.get(edit_key, False):
                with st.form(key=f"label-form-{device_id}"):
                    new_label = st.text_input(
                        "Nama lokasi", value=label, key=f"label-{device_id}"
                    )
                    save_submitted = st.form_submit_button("Simpan")
                    cancel_submitted = st.form_submit_button("Batal")
                if save_submitted:
                    save_label(device_id, new_label)
                    st.session_state[edit_key] = False
                    st.rerun()
                if cancel_submitted:
                    st.session_state[edit_key] = False
                    st.rerun()

    with st.container():
        st.subheader("Kamera terdeteksi")
        target_url = active_camera_url or f"http://{CAMERA_MDNS_HOST}"
        if not cameras:
            st.caption(
                f"Belum ada kamera. Nyalakan ESP32-CAM dan pastikan dashboard bisa "
                f"membuka {target_url}/status."
            )
            if camera_error:
                st.caption(f"Status terakhir: {camera_error}")
        else:
            preview_columns = st.columns(min(2, len(cameras)))
            for index, camera_id in enumerate(sorted(cameras)):
                camera = cameras[camera_id]
                with preview_columns[index % len(preview_columns)]:
                    if not camera.get("online", False):
                        st.warning(f"Kamera **{camera_id}** sedang offline.")
                    elif camera_id in streamed_camera_ids:
                        st.info(
                            f"Live stream **{camera_id}** sedang aktif di panel "
                            "**Kamera alarm** di atas."
                        )
                    else:
                        camera_title, camera_subtitle = describe_camera_target(
                            camera_id, camera_links, labels
                        )
                        render_camera_view(
                            camera_title,
                            camera_subtitle,
                            camera_id,
                            camera,
                            active_camera_url,
                            alarm_active=False,
                            use_stream=True,
                            stream_nonce=stream_nonce,
                        )

    with st.expander("Pengaturan URL kamera"):
        current_override = load_camera_url_override()
        with st.form("camera-url-form"):
            url_input = st.text_input(
                "IP atau URL ESP32-CAM (kosongkan untuk otomatis via esp32cam.local)",
                value=current_override,
                placeholder="contoh: 192.168.43.100",
            )
            url_saved = st.form_submit_button("Simpan URL kamera")
        if url_saved:
            save_camera_url_override(url_input)
            st.rerun()

    st.subheader("Aktivitas")
    if not events:
        st.caption("Belum ada perubahan status alarm.")
    for event in events[:8]:
        event_label = labels.get(event["device_id"]) or event["device_id"]
        action = "Alarm aktif" if event["active"] else "Alarm berhenti"
        st.write(
            f"{event['time'].strftime('%H:%M:%S')} - {action} - "
            f"{event_label} - {event['source']}"
        )


st.set_page_config(page_title="Alarm Ruang Keamanan", layout="wide")
init_database()
maybe_show_sound_dialog()


@st.fragment(run_every="1s")
def live_dashboard() -> None:
    render_dashboard()


live_dashboard()
