import json
import os
import sqlite3
import time
from datetime import datetime, timezone, timedelta
import requests
import paho.mqtt.client as mqtt

# Configuration is read from environment variables so no secrets live in the repo.
DEVICE_ID = os.environ.get("DEVICE_ID", "pwrlog-x7k2m9")
MQTT_HOST = os.environ.get("MQTT_HOST", "broker.hivemq.com")
MQTT_PORT = int(os.environ.get("MQTT_PORT", "1883"))

TELEGRAM_TOKEN = os.environ.get("TELEGRAM_TOKEN", "YOUR_BOT_TOKEN")
TELEGRAM_CHAT_ID = os.environ.get("TELEGRAM_CHAT_ID", "YOUR_CHAT_ID")
DB_FILE = os.environ.get("DB_FILE", "power_logger.db")

IRAN_TZ = timezone(timedelta(hours=3, minutes=30))


def init_db():
    conn = sqlite3.connect(DB_FILE)
    cur = conn.cursor()
    cur.execute(
        """
        CREATE TABLE IF NOT EXISTS events (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            device TEXT,
            event_type TEXT,
            ts INTEGER,
            duration_s INTEGER,
            temp REAL
        )
        """
    )
    cur.execute(
        """
        CREATE TABLE IF NOT EXISTS telemetry (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            device TEXT,
            ts INTEGER,
            temp REAL,
            hum REAL,
            mains INTEGER,
            outages INTEGER,
            down_s INTEGER,
            longest_s INTEGER,
            rssi INTEGER
        )
        """
    )
    conn.commit()
    conn.close()


def format_ts(ts):
    return datetime.fromtimestamp(ts, tz=IRAN_TZ).strftime("%Y-%m-%d %H:%M:%S")


def format_duration(seconds):
    h = seconds // 3600
    m = (seconds % 3600) // 60
    s = seconds % 60
    return f"{h:02d}:{m:02d}:{s:02d}"


def send_telegram(text):
    if TELEGRAM_TOKEN == "YOUR_BOT_TOKEN":
        print(text)
        return
    url = f"https://api.telegram.org/bot{TELEGRAM_TOKEN}/sendMessage"
    try:
        r = requests.post(
            url,
            json={"chat_id": TELEGRAM_CHAT_ID, "text": text, "parse_mode": "HTML"},
            timeout=10,
        )
        if not r.ok:
            print(f"Telegram error {r.status_code}: {r.text[:200]}")
    except Exception as e:
        print(f"Telegram send error: {e}")


def get_stats_text():
    conn = sqlite3.connect(DB_FILE)
    cur = conn.cursor()
    cur.execute(
        "SELECT COUNT(*), COALESCE(SUM(duration_s), 0), COALESCE(MAX(duration_s), 0) "
        "FROM events WHERE event_type = 'outage_end'"
    )
    count, total_down, longest = cur.fetchone()
    cur.execute("SELECT AVG(temp), AVG(hum) FROM telemetry")
    avg_temp, avg_hum = cur.fetchone()
    conn.close()

    temp_str = f"{avg_temp:.1f} C" if avg_temp is not None else "Unknown"
    hum_str = f"{avg_hum:.1f} %" if avg_hum is not None else "Unknown"

    return (
        "<b>آمار قطعی برق و دما</b>\n"
        f"تعداد قطعی های تکمیل شده: <b>{count}</b>\n"
        f"مجموع مدت قطعی: <b>{format_duration(total_down)}</b>\n"
        f"طولانی ترین قطعی: <b>{format_duration(longest)}</b>\n"
        f"میانگین دمای اتاق: <b>{temp_str}</b>\n"
        f"میانگین رطوبت: <b>{hum_str}</b>"
    )


def on_connect(client, userdata, flags, rc, properties=None):
    print(f"Connected to MQTT broker (rc={rc})")
    client.subscribe(f"iot/{DEVICE_ID}/event")
    client.subscribe(f"iot/{DEVICE_ID}/telemetry")
    client.subscribe(f"iot/{DEVICE_ID}/status")


def on_message(client, userdata, msg):
    topic = msg.topic
    payload_str = msg.payload.decode("utf-8", errors="ignore")
    print(f"[{topic}] {payload_str}")

    if topic.endswith("/status"):
        status_fa = "آنلاین" if payload_str == "online" else "آفلاین"
        send_telegram(f"وضعیت دستگاه <code>{DEVICE_ID}</code>: <b>{status_fa}</b>")
        return

    try:
        data = json.loads(payload_str)
    except json.JSONDecodeError:
        return

    conn = sqlite3.connect(DB_FILE)
    cur = conn.cursor()

    if topic.endswith("/event"):
        ev_type = data.get("event")
        ts = data.get("ts", int(time.time()))
        duration_s = data.get("duration_s", 0)
        temp = data.get("temp")

        cur.execute(
            "INSERT INTO events (device, event_type, ts, duration_s, temp) VALUES (?, ?, ?, ?, ?)",
            (data.get("device"), ev_type, ts, duration_s, temp),
        )
        conn.commit()

        t_str = f"{temp} C" if temp is not None else "Unknown"
        if ev_type == "outage_start":
            send_telegram(
                "<b>گزارش قطعی برق</b>\n"
                f"زمان: {format_ts(ts)}\n"
                f"دمای اتاق: {t_str}"
            )
        elif ev_type == "outage_end":
            send_telegram(
                "<b>گزارش وصل مجدد برق</b>\n"
                f"زمان: {format_ts(ts)}\n"
                f"مدت قطعی: {format_duration(duration_s)}\n"
                f"دمای اتاق: {t_str}\n\n"
                + get_stats_text()
            )

    elif topic.endswith("/telemetry"):
        cur.execute(
            """INSERT INTO telemetry
               (device, ts, temp, hum, mains, outages, down_s, longest_s, rssi)
               VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)""",
            (
                data.get("device"),
                data.get("ts"),
                data.get("temp"),
                data.get("hum"),
                data.get("mains"),
                data.get("outages"),
                data.get("down_s"),
                data.get("longest_s"),
                data.get("rssi"),
            ),
        )
        conn.commit()

    conn.close()


def main():
    init_db()
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
    print(f"Listening on iot/{DEVICE_ID}/#")
    client.loop_forever()


if __name__ == "__main__":
    main()
