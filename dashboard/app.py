import hmac
import base64
import csv
import html
import io
import logging
import os
import secrets
import threading
import time
from datetime import date, datetime, timedelta, timezone
from email.message import EmailMessage
from pathlib import Path
from zoneinfo import ZoneInfo

import requests
from dotenv import load_dotenv
from flask import Flask, Response, jsonify, redirect, render_template, request, session, url_for
from sqlalchemy import Boolean, DateTime, Float, Integer, String, Text, create_engine, desc, func, inspect, select, text
from sqlalchemy.orm import DeclarativeBase, Mapped, Session, mapped_column


load_dotenv(Path(__file__).resolve().parent / ".env")
logging.basicConfig(level=os.getenv("LOG_LEVEL", "INFO"))
log = logging.getLogger("greenhouse_dashboard")
app = Flask(__name__)
configured_secret_key = os.getenv("SECRET_KEY", "").strip()
if configured_secret_key.startswith("CHANGE_THIS"):
    configured_secret_key = ""
if os.getenv("RENDER") and not configured_secret_key:
    raise RuntimeError("Set SECRET_KEY in the hosting provider to protect login sessions.")
app.secret_key = configured_secret_key or secrets.token_hex(32)
app.config.update(
    SESSION_COOKIE_HTTPONLY=True,
    SESSION_COOKIE_SAMESITE="Lax",
    SESSION_COOKIE_SECURE=bool(os.getenv("RENDER") or os.getenv("SESSION_COOKIE_SECURE", "").lower() == "true"),
    PERMANENT_SESSION_LIFETIME=timedelta(hours=12),
)

if os.getenv("RENDER"):
    if not os.getenv("DASHBOARD_PASSWORD", "").strip() or os.getenv("DASHBOARD_PASSWORD", "").startswith("CHANGE_THIS"):
        raise RuntimeError("Set a strong DASHBOARD_PASSWORD in the hosting provider before exposing this dashboard.")
    if not os.getenv("INGEST_API_KEY", "").strip() or os.getenv("INGEST_API_KEY", "").startswith("CHANGE_THIS"):
        raise RuntimeError("Set a unique INGEST_API_KEY in the hosting provider before exposing the ingest API.")
    if configured_secret_key.startswith("CHANGE_THIS"):
        raise RuntimeError("Replace the sample SECRET_KEY in the hosting provider with a random secret.")

default_db = Path(__file__).resolve().parent / "data" / "greenhouse.db"
default_db.parent.mkdir(parents=True, exist_ok=True)
database_url = os.getenv("DATABASE_URL") or f"sqlite:///{default_db.as_posix()}"
if database_url.startswith("postgres://"):
    database_url = "postgresql+psycopg://" + database_url[len("postgres://") :]
elif database_url.startswith("postgresql://"):
    database_url = "postgresql+psycopg://" + database_url[len("postgresql://") :]

engine_options = {"pool_pre_ping": True}
if database_url.startswith("sqlite:"):
    engine_options["connect_args"] = {"check_same_thread": False}
engine = create_engine(database_url, **engine_options)


class Base(DeclarativeBase):
    pass


class Sample(Base):
    __tablename__ = "samples"

    id: Mapped[int] = mapped_column(Integer, primary_key=True)
    recorded_at: Mapped[datetime] = mapped_column(DateTime, index=True)
    temperature: Mapped[float | None] = mapped_column(Float, nullable=True)
    humidity: Mapped[float | None] = mapped_column(Float, nullable=True)
    soil_moisture: Mapped[float | None] = mapped_column(Float, nullable=True)
    fan: Mapped[bool] = mapped_column(Boolean, default=False)
    pump: Mapped[bool] = mapped_column(Boolean, default=False)
    buzzer: Mapped[bool] = mapped_column(Boolean, default=False)
    auto_mode: Mapped[bool] = mapped_column(Boolean, default=True)
    temp_threshold: Mapped[float] = mapped_column(Float, default=32.0)
    soil_threshold: Mapped[float] = mapped_column(Float, default=40.0)
    system_status: Mapped[str] = mapped_column(String(200), default="")
    source: Mapped[str] = mapped_column(String(32), default="blynk")


class Event(Base):
    __tablename__ = "events"

    id: Mapped[int] = mapped_column(Integer, primary_key=True)
    recorded_at: Mapped[datetime] = mapped_column(DateTime, index=True)
    resolved_at: Mapped[datetime | None] = mapped_column(DateTime, nullable=True)
    kind: Mapped[str] = mapped_column(String(60), index=True)
    source: Mapped[str] = mapped_column(String(32), default="blynk", index=True)
    title: Mapped[str] = mapped_column(String(120))
    message: Mapped[str] = mapped_column(Text)
    email_status: Mapped[str] = mapped_column(String(40), default="not_configured")


class DailyReportDispatch(Base):
    __tablename__ = "daily_report_dispatches"

    report_date: Mapped[str] = mapped_column(String(10), primary_key=True)
    attempted_at: Mapped[datetime] = mapped_column(DateTime)
    sent_at: Mapped[datetime | None] = mapped_column(DateTime, nullable=True)
    status: Mapped[str] = mapped_column(String(24), default="sending")
    detail: Mapped[str] = mapped_column(String(240), default="")


class AppSetting(Base):
    __tablename__ = "app_settings"

    key: Mapped[str] = mapped_column(String(80), primary_key=True)
    value: Mapped[str] = mapped_column(String(240))


Base.metadata.create_all(engine)
if "source" not in {column["name"] for column in inspect(engine).get_columns("events")}:
    # Keep old rows identifiable as legacy instead of mixing them into new live alerts.
    with engine.begin() as connection:
        connection.execute(text("ALTER TABLE events ADD COLUMN source VARCHAR(32) NOT NULL DEFAULT 'legacy'"))

status_lock = threading.Lock()
login_attempts = {}
login_attempts_lock = threading.Lock()
def blynk_token() -> str:
    token = os.getenv("BLYNK_AUTH_TOKEN", "").strip()
    if token.startswith(("PASTE_", "YOUR_", "Dien_")):
        return ""
    return token


runtime_status = {
    "source": "Blynk poll" if blynk_token() else "Test/local",
    "last_success": None,
    "last_error": None,
    "polling": bool(blynk_token()),
}
poller_started = False
poller_lock = threading.Lock()
report_lock = threading.Lock()


SETTING_DEFAULTS = {
    "email_enabled": "true",
    "email_cooldown_minutes": os.getenv("EMAIL_ALERT_COOLDOWN_MINUTES", "15"),
    "daily_report_enabled": os.getenv("DAILY_REPORT_ENABLED", "true"),
    "daily_report_time": f"{int(os.getenv('DAILY_REPORT_HOUR', '20')):02d}:{int(os.getenv('DAILY_REPORT_MINUTE', '0')):02d}",
    "last_email_sent_at": "",
}


def setting_value(session_db: Session, key: str) -> str:
    row = session_db.get(AppSetting, key)
    return row.value if row else SETTING_DEFAULTS[key]


def read_settings() -> dict:
    with Session(engine) as session_db:
        values = {key: setting_value(session_db, key) for key in SETTING_DEFAULTS}
    try:
        cooldown = int(values["email_cooldown_minutes"])
    except ValueError:
        cooldown = 15
    try:
        datetime.strptime(values["daily_report_time"], "%H:%M")
        report_time = values["daily_report_time"]
    except ValueError:
        report_time = "20:00"
    return {
        "emailEnabled": values["email_enabled"].lower() == "true",
        "emailCooldownMinutes": max(0, min(1440, cooldown)),
        "dailyReportEnabled": values["daily_report_enabled"].lower() == "true",
        "dailyReportTime": report_time,
    }


def utc_now() -> datetime:
    return datetime.now(timezone.utc).replace(tzinfo=None)


def as_utc_string(value: datetime | None) -> str | None:
    return value.replace(tzinfo=timezone.utc).isoformat() if value else None


def local_timezone():
    try:
        return ZoneInfo(os.getenv("REPORT_TIMEZONE", "Asia/Ho_Chi_Minh"))
    except Exception:
        return timezone.utc


def report_window(report_day: date):
    zone = local_timezone()
    local_start = datetime.combine(report_day, datetime.min.time(), tzinfo=zone)
    local_end = local_start + timedelta(days=1)
    return local_start.astimezone(timezone.utc).replace(tzinfo=None), local_end.astimezone(timezone.utc).replace(tzinfo=None)


def branded_email_html(title: str, content_html: str, tone: str = "green", eyebrow: str = "SMART GREENHOUSE · NHÓM 3") -> str:
    accent = {"alert": "#c94f45", "success": "#218457", "info": "#287a5b"}.get(tone, "#218457")
    return f"""<!doctype html><html><body style="margin:0;background:#f2f6f3;font-family:Arial,Helvetica,sans-serif;color:#183328">
      <table role="presentation" width="100%" cellspacing="0" cellpadding="0" style="background:#f2f6f3;padding:28px 12px"><tr><td align="center">
      <table role="presentation" width="620" cellspacing="0" cellpadding="0" style="max-width:620px;width:100%;background:#fff;border:1px solid #e3ebe5;border-radius:18px;overflow:hidden">
      <tr><td style="background:{accent};padding:22px 28px;color:#fff"><div style="font-size:11px;letter-spacing:1.6px;font-weight:bold;opacity:.85">{html.escape(eyebrow)}</div><div style="font-size:23px;font-weight:bold;margin-top:8px">{html.escape(title)}</div></td></tr>
      <tr><td style="padding:26px 28px;font-size:15px;line-height:1.65">{content_html}</td></tr>
      <tr><td style="padding:15px 28px;background:#f7faf8;color:#728078;font-size:11px">Thông báo tự động từ hệ thống giám sát nhà kính.</td></tr>
      </table></td></tr></table></body></html>"""


def build_daily_summary(report_day: date, source_filter: str = "blynk") -> dict:
    start, end = report_window(report_day)
    with Session(engine) as session:
        sample_query = select(Sample).where(Sample.recorded_at >= start, Sample.recorded_at < end)
        event_query = select(Event).where(Event.recorded_at >= start, Event.recorded_at < end)
        if source_filter in {"blynk", "test/post"}:
            sample_query = sample_query.where(Sample.source == source_filter)
            event_query = event_query.where(Event.source == source_filter)
        samples = session.scalars(sample_query.order_by(Sample.recorded_at)).all()
        events = session.scalars(event_query.order_by(Event.recorded_at)).all()

    def mean(attr):
        values = [getattr(row, attr) for row in samples if getattr(row, attr) is not None]
        return sum(values) / len(values) if values else None

    def extreme(attr, chooser):
        values = [row for row in samples if getattr(row, attr) is not None]
        if not values:
            return None
        chosen = chooser(values, key=lambda row: getattr(row, attr))
        return {"value": getattr(chosen, attr), "time": as_utc_string(chosen.recorded_at)}

    worst = None
    for row in samples:
        cases = []
        if row.temperature is not None and row.temp_threshold > 0 and row.temperature > row.temp_threshold:
            excess = row.temperature - row.temp_threshold
            cases.append((excess / row.temp_threshold, {
                "type": "Nhiệt độ cao", "value": row.temperature, "threshold": row.temp_threshold,
                "difference": excess, "time": as_utc_string(row.recorded_at),
            }))
        if row.soil_moisture is not None and row.soil_threshold > 0 and row.soil_moisture < row.soil_threshold:
            deficit = row.soil_threshold - row.soil_moisture
            cases.append((deficit / row.soil_threshold, {
                "type": "Đất khô", "value": row.soil_moisture, "threshold": row.soil_threshold,
                "difference": deficit, "time": as_utc_string(row.recorded_at),
            }))
        if cases:
            score, case = max(cases, key=lambda item: item[0])
            if worst is None or score > worst["score"]:
                worst = {**case, "score": score}

    alert_events = [item for item in events if item.kind in {"temperature_high", "soil_dry"}]
    summary = {
        "date": report_day.isoformat(),
        "source": source_filter,
        "timezone": os.getenv("REPORT_TIMEZONE", "Asia/Ho_Chi_Minh"),
        "sampleCount": len(samples),
        "pollIntervalSeconds": max(5, int(os.getenv("BLYNK_POLL_SECONDS", "10"))),
        "averageTemperature": mean("temperature"),
        "averageHumidity": mean("humidity"),
        "averageSoilMoisture": mean("soil_moisture"),
        "averageTemperatureThreshold": mean("temp_threshold"),
        "averageSoilThreshold": mean("soil_threshold"),
        "maxTemperature": extreme("temperature", max),
        "minTemperature": extreme("temperature", min),
        "minHumidity": extreme("humidity", min),
        "maxHumidity": extreme("humidity", max),
        "minSoilMoisture": extreme("soil_moisture", min),
        "maxSoilMoisture": extreme("soil_moisture", max),
        "temperatureAlertCount": sum(item.kind == "temperature_high" for item in alert_events),
        "soilDryAlertCount": sum(item.kind == "soil_dry" for item in alert_events),
        "otherEventCount": sum(item.kind not in {"temperature_high", "soil_dry", "temperature_high_recovered", "soil_dry_recovered"} for item in events),
        "worstEpisode": worst,
        "events": [{"time": as_utc_string(item.recorded_at), "title": item.title, "message": item.message, "emailStatus": item.email_status} for item in events],
    }
    return summary


def summary_email_content(summary: dict) -> tuple[str, str]:
    def value(key, digits=1, suffix=""):
        raw = summary.get(key)
        return "Chưa có dữ liệu" if raw is None else f"{raw:.{digits}f}{suffix}"

    def extreme_text(key, digits=1, suffix=""):
        item = summary.get(key)
        if not item:
            return "—"
        at = datetime.fromisoformat(item["time"]).astimezone(local_timezone()).strftime("%H:%M")
        return f"{item['value']:.{digits}f}{suffix} lúc {at}"

    worst = summary.get("worstEpisode")
    if worst:
        at = datetime.fromisoformat(worst["time"]).astimezone(local_timezone()).strftime("%H:%M")
        worst_text = f"{worst['type']}: {worst['value']:.1f} (ngưỡng {worst['threshold']:.1f}), lệch {worst['difference']:.1f} lúc {at}"
    else:
        worst_text = "Không ghi nhận lần vượt ngưỡng trong ngày."
    body = "\n".join([
        f"BÁO CÁO NHÀ KÍNH NGÀY {summary['date']} ({summary['timezone']})",
        f"Số bản ghi: {summary['sampleCount']} (mỗi lần poll khoảng {summary['pollIntervalSeconds']} giây; các lần đọc có thể giống nhau)",
        f"Nhiệt độ trung bình: {value('averageTemperature', 1, ' °C')} | Ngưỡng trung bình: {value('averageTemperatureThreshold', 1, ' °C')}",
        f"Độ ẩm không khí trung bình: {value('averageHumidity', 1, ' %')} (thấp nhất {extreme_text('minHumidity', 1, ' %')}; cao nhất {extreme_text('maxHumidity', 1, ' %')})",
        f"Độ ẩm đất trung bình: {value('averageSoilMoisture', 1, ' %')} | Ngưỡng bơm trung bình: {value('averageSoilThreshold', 1, ' %')}",
        f"Đất khô thấp nhất: {extreme_text('minSoilMoisture', 1, ' %')}",
        f"Nhiệt độ cao nhất: {extreme_text('maxTemperature', 1, ' °C')}",
        f"Cảnh báo nhiệt độ: {summary['temperatureAlertCount']} | Cảnh báo đất khô: {summary['soilDryAlertCount']} | Sự kiện khác: {summary['otherEventCount']}",
        f"Tình huống nghiêm trọng nhất (so theo tỷ lệ lệch ngưỡng): {worst_text}",
        "", "Sự kiện trong ngày:",
        *([f"- {datetime.fromisoformat(item['time']).astimezone(local_timezone()).strftime('%H:%M')} | {item['title']}: {item['message']}" for item in summary['events']] or ["- Không có sự kiện."]),
    ])
    rows = [
        ("Nhiệt độ trung bình / ngưỡng", f"{value('averageTemperature', 1, ' °C')} / {value('averageTemperatureThreshold', 1, ' °C')}"),
        ("Độ ẩm không khí trung bình", value("averageHumidity", 1, " %")),
        ("Độ ẩm đất trung bình / ngưỡng bơm", f"{value('averageSoilMoisture', 1, ' %')} / {value('averageSoilThreshold', 1, ' %')}"),
        ("Nhiệt độ cao nhất", extreme_text("maxTemperature", 1, " °C")),
        ("Độ ẩm không khí thấp nhất / cao nhất", f"{extreme_text('minHumidity', 1, ' %')} / {extreme_text('maxHumidity', 1, ' %')}"),
        ("Độ ẩm đất thấp nhất", extreme_text("minSoilMoisture", 1, " %")),
        ("Cảnh báo nhiệt độ / đất khô", f"{summary['temperatureAlertCount']} / {summary['soilDryAlertCount']}"),
        ("Số bản ghi (chu kỳ poll)", f"{summary['sampleCount']} (khoảng {summary['pollIntervalSeconds']} giây/lần)"),
    ]
    table = "".join(f"<tr><th style='text-align:left;padding:8px;border-bottom:1px solid #ddd'>{html.escape(label)}</th><td style='padding:8px;border-bottom:1px solid #ddd'>{html.escape(str(data))}</td></tr>" for label, data in rows)
    events_html = "".join(f"<li><b>{html.escape(datetime.fromisoformat(item['time']).astimezone(local_timezone()).strftime('%H:%M'))} · {html.escape(item['title'])}</b><br>{html.escape(item['message'])}</li>" for item in summary["events"]) or "<li>Không có sự kiện trong ngày.</li>"
    report_content = f"<p style='color:#718078'>{summary['sampleCount']} bản ghi trong ngày · Poll khoảng mỗi {summary['pollIntervalSeconds']} giây · {html.escape(summary['timezone'])}</p><table style='border-collapse:collapse;width:100%;font-size:14px'>{table}</table><h3 style='margin:26px 0 8px'>Tình huống nghiêm trọng nhất</h3><p style='margin-top:0'>{html.escape(worst_text)}</p><h3 style='margin:26px 0 8px'>Nhật ký trong ngày</h3><ul style='padding-left:20px;line-height:1.7'>{events_html}</ul>"
    html_body = branded_email_html(f"Báo cáo nhà kính · {summary['date']}", report_content, "info", f"BÁO CÁO NGÀY · {summary['timezone']}")
    return body, html_body


def build_daily_csv(report_day: date, summary: dict) -> bytes:
    """Build an Excel-friendly CSV with daily metrics, raw samples, and events."""
    source_filter = summary.get("source", "blynk")
    start, end = report_window(report_day)
    with Session(engine) as session:
        sample_query = select(Sample).where(Sample.recorded_at >= start, Sample.recorded_at < end)
        event_query = select(Event).where(Event.recorded_at >= start, Event.recorded_at < end)
        if source_filter in {"blynk", "test/post"}:
            sample_query = sample_query.where(Sample.source == source_filter)
            event_query = event_query.where(Event.source == source_filter)
        samples = session.scalars(sample_query.order_by(Sample.recorded_at)).all()
        events = session.scalars(event_query.order_by(Event.recorded_at)).all()

    buffer = io.StringIO(newline="")
    writer = csv.writer(buffer)

    def safe_cell(value):
        if isinstance(value, str) and value.lstrip().startswith(("=", "+", "-", "@", "\t", "\r")):
            return "'" + value
        return value

    def local_time(value):
        if not value:
            return ""
        parsed = datetime.fromisoformat(value) if isinstance(value, str) else value
        if parsed.tzinfo is None:
            parsed = parsed.replace(tzinfo=timezone.utc)
        return parsed.astimezone(local_timezone()).strftime("%Y-%m-%d %H:%M:%S")

    def metric_row(name, value, unit="", at="", threshold="", note=""):
        writer.writerow(["Tổng hợp", at, name, value, unit, threshold, note])

    writer.writerow(["BÁO CÁO NHÀ KÍNH", "Ngày", summary["date"], "Nguồn", source_filter, "Múi giờ", summary["timezone"]])
    writer.writerow([])
    writer.writerow(["TỔNG HỢP TRONG NGÀY"])
    writer.writerow(["Nhóm", "Thời gian", "Thông số", "Giá trị", "Đơn vị", "Ngưỡng", "Ghi chú"])
    metric_row("Số mẫu", summary["sampleCount"], "lần poll", note=f"Khoảng {summary['pollIntervalSeconds']} giây/lần; các lần đọc có thể trùng giá trị")

    for name, key, unit, threshold_key in (
        ("Nhiệt độ trung bình", "averageTemperature", "°C", "averageTemperatureThreshold"),
        ("Độ ẩm không khí trung bình", "averageHumidity", "%", None),
        ("Độ ẩm đất trung bình", "averageSoilMoisture", "%", "averageSoilThreshold"),
    ):
        value = summary.get(key)
        threshold = summary.get(threshold_key) if threshold_key else None
        metric_row(
            name,
            "" if value is None else round(value, 2),
            unit,
            threshold="" if threshold is None else round(threshold, 2),
        )

    for name, key, unit in (
        ("Nhiệt độ thấp nhất", "minTemperature", "°C"),
        ("Nhiệt độ cao nhất", "maxTemperature", "°C"),
        ("Độ ẩm không khí thấp nhất", "minHumidity", "%"),
        ("Độ ẩm không khí cao nhất", "maxHumidity", "%"),
        ("Độ ẩm đất thấp nhất", "minSoilMoisture", "%"),
        ("Độ ẩm đất cao nhất", "maxSoilMoisture", "%"),
    ):
        extreme = summary.get(key)
        metric_row(name, "" if not extreme else round(extreme["value"], 2), unit, at="" if not extreme else local_time(extreme["time"]))

    metric_row("Cảnh báo nhiệt độ", summary["temperatureAlertCount"], "lần")
    metric_row("Cảnh báo đất khô", summary["soilDryAlertCount"], "lần")
    metric_row("Sự kiện khác", summary["otherEventCount"], "lần")
    worst = summary.get("worstEpisode")
    if worst:
        unit = "%" if worst["type"] == "Đất khô" else "°C"
        metric_row("Tình huống nghiêm trọng nhất", round(worst["value"], 2), unit, at=local_time(worst["time"]), threshold=round(worst["threshold"], 2), note=f"{worst['type']}; lệch {worst['difference']:.2f}{unit}")
    else:
        metric_row("Tình huống nghiêm trọng nhất", "Không ghi nhận vượt ngưỡng")

    writer.writerow([])
    writer.writerow(["MẪU CẢM BIẾN"])
    writer.writerow(["Thời gian", "Nhiệt độ (°C)", "Ngưỡng nhiệt (°C)", "Độ ẩm không khí (%)", "Độ ẩm đất (%)", "Ngưỡng đất (%)", "Quạt", "Bơm", "Còi", "Chế độ", "Nguồn"])
    for item in samples:
        writer.writerow([
            local_time(item.recorded_at), item.temperature, item.temp_threshold, item.humidity,
            item.soil_moisture, item.soil_threshold, "BẬT" if item.fan else "TẮT",
            "BẬT" if item.pump else "TẮT", "BẬT" if item.buzzer else "TẮT",
            "AUTO" if item.auto_mode else "MANUAL", item.source,
        ])

    writer.writerow([])
    writer.writerow(["NHẬT KÝ SỰ KIỆN"])
    writer.writerow(["Thời gian", "Loại", "Tiêu đề", "Nội dung", "Trạng thái email", "Nguồn"])
    for item in events:
        writer.writerow([local_time(item.recorded_at), item.kind, item.title, item.message, item.email_status, item.source])

    output = io.StringIO(newline="")
    # Prefix text cells to prevent spreadsheet formula execution when opening CSV files.
    output_writer = csv.writer(output)
    for row in csv.reader(io.StringIO(buffer.getvalue())):
        output_writer.writerow([safe_cell(cell) for cell in row])
    return ("\ufeff" + output.getvalue()).encode("utf-8")


def parse_bool(value) -> bool:
    if isinstance(value, bool):
        return value
    if isinstance(value, (int, float)):
        return value != 0
    return str(value or "").strip().lower() in {"1", "true", "on", "yes", "bat", "auto"}


def number(value, fallback=None):
    if isinstance(value, list):
        value = value[-1] if value else None
    try:
        return float(value)
    except (TypeError, ValueError):
        return fallback


def pin(data: dict, name: str, default=None):
    return data.get(name, data.get(name.upper(), default))


def normalize_sample(payload: dict, source: str) -> dict:
    temperature = number(payload.get("temperature", pin(payload, "v0")))
    humidity = number(payload.get("humidity", pin(payload, "v1")))
    soil = number(payload.get("soil_moisture", payload.get("soilMoisture", pin(payload, "v2"))))
    if temperature is None and humidity is None and soil is None:
        raise ValueError("Payload needs at least one sensor value: temperature, humidity, or soilMoisture.")

    status = payload.get("system_status", payload.get("systemStatus", pin(payload, "v9", "")))
    return {
        "recorded_at": utc_now(),
        "temperature": temperature,
        "humidity": humidity,
        "soil_moisture": soil,
        "fan": parse_bool(payload.get("fan", payload.get("fanStatus", pin(payload, "v3", 0)))),
        "pump": parse_bool(payload.get("pump", payload.get("pumpStatus", pin(payload, "v4", 0)))),
        "buzzer": parse_bool(payload.get("buzzer", payload.get("buzzerStatus", pin(payload, "v5", 0)))),
        "auto_mode": parse_bool(payload.get("auto_mode", payload.get("autoMode", pin(payload, "v6", 1)))),
        "temp_threshold": number(payload.get("temp_threshold", payload.get("tempThreshold", pin(payload, "v7", 32))), 32.0),
        "soil_threshold": number(payload.get("soil_threshold", payload.get("soilThreshold", pin(payload, "v8", 40))), 40.0),
        "system_status": str(status or ""),
        "source": source,
    }


def clean_env_value(name: str) -> str:
    value = os.getenv(name, "").strip()
    if value.startswith(("PASTE_", "CHANGE_THIS", "your-", "YOUR_")):
        return ""
    return value


def email_provider() -> str:
    configured = os.getenv("EMAIL_PROVIDER", "auto").strip().lower()
    return configured if configured in {"auto", "resend", "smtp"} else "auto"


def email_configuration() -> tuple[bool, str]:
    provider = email_provider()
    recipient = clean_env_value("EMAIL_TO")
    resend_ready = bool(clean_env_value("RESEND_API_KEY") and recipient)
    smtp_ready = bool(
        clean_env_value("SMTP_HOST")
        and clean_env_value("SMTP_USERNAME")
        and clean_env_value("SMTP_PASSWORD")
        and recipient
    )
    if provider == "resend":
        return resend_ready, "Resend" if resend_ready else "Resend thiếu API key hoặc EMAIL_TO"
    if provider == "smtp":
        return smtp_ready, "SMTP" if smtp_ready else "SMTP thiếu thông tin hoặc EMAIL_TO"
    if resend_ready:
        return True, "Resend"
    if smtp_ready:
        return True, "SMTP"
    return False, "Chưa cấu hình Resend hoặc SMTP"


def send_email(
    subject: str,
    body: str,
    html_body: str | None = None,
    attachments: list[dict] | None = None,
) -> tuple[str, str]:
    to_addresses = [item.strip() for item in os.getenv("EMAIL_TO", "").split(",") if item.strip()]
    if not to_addresses:
        return "not_configured", "EMAIL_TO is empty"

    provider = email_provider()
    resend_key = clean_env_value("RESEND_API_KEY")
    use_resend = provider == "resend" or (provider == "auto" and bool(resend_key))
    if use_resend:
        if not resend_key:
            return "not_configured", "EMAIL_PROVIDER=resend nhưng chưa có RESEND_API_KEY hợp lệ"
        response = requests.post(
            "https://api.resend.com/emails",
            headers={"Authorization": f"Bearer {resend_key}"},
            json={
                "from": os.getenv("EMAIL_FROM", "Greenhouse <onboarding@resend.dev>"),
                "to": to_addresses,
                "subject": subject,
                "text": body,
                **({"html": html_body} if html_body else {}),
                **({"attachments": [
                    {
                        "filename": item["filename"],
                        "content": base64.b64encode(item["content"]).decode("ascii"),
                        "content_type": item.get("content_type", "application/octet-stream"),
                    }
                    for item in attachments
                ]} if attachments else {}),
            },
            timeout=12,
        )
        if response.ok:
            detail = "Email sent through Resend with report attachment" if attachments else "Email sent through Resend"
            return "sent", detail
        log.warning("Resend rejected email with HTTP %s", response.status_code)
        try:
            provider_message = str(response.json().get("message", ""))[:220]
        except (ValueError, AttributeError):
            provider_message = ""
        detail = f"Resend HTTP {response.status_code}"
        if provider_message:
            detail += f": {provider_message}"
        return "failed", detail

    if provider == "resend":
        return "not_configured", "Resend API key is missing"

    smtp_host = clean_env_value("SMTP_HOST")
    smtp_user = clean_env_value("SMTP_USERNAME")
    smtp_password = clean_env_value("SMTP_PASSWORD")
    if not (smtp_host and smtp_user and smtp_password):
        return "not_configured", "Chưa cấu hình email. Chọn Resend hoặc SMTP trong dashboard/.env"

    import smtplib

    message = EmailMessage()
    message["From"] = os.getenv("EMAIL_FROM", smtp_user)
    message["To"] = ", ".join(to_addresses)
    message["Subject"] = subject
    message.set_content(body)
    if html_body:
        message.add_alternative(html_body, subtype="html")
    for item in attachments or []:
        is_csv = item.get("content_type") == "text/csv"
        message.add_attachment(
            item["content"],
            maintype="text" if is_csv else "application",
            subtype="csv" if is_csv else "octet-stream",
            filename=item["filename"],
        )
    port = int(os.getenv("SMTP_PORT", "587"))
    with smtplib.SMTP(smtp_host, port, timeout=12) as client:
        client.ehlo()
        if os.getenv("SMTP_USE_TLS", "true").lower() != "false":
            client.starttls()
            client.ehlo()
        client.login(smtp_user, smtp_password)
        client.send_message(message)
    return "sent", "Email sent through SMTP"


def record_event(session: Session, kind: str, title: str, message: str, email=True, source="blynk") -> Event:
    event = Event(recorded_at=utc_now(), kind=kind, source=source, title=title, message=message)
    session.add(event)
    session.flush()
    if email:
        if source != "blynk":
            status, detail = "test_suppressed", "Dữ liệu thử nghiệm không gửi email thật"
        elif setting_value(session, "email_enabled").lower() != "true":
            status, detail = "disabled", "Email đã tắt trên dashboard"
        else:
            try:
                cooldown = max(0, min(1440, int(setting_value(session, "email_cooldown_minutes"))))
            except ValueError:
                cooldown = 15
            last_sent_text = setting_value(session, "last_email_sent_at")
            last_sent = datetime.fromisoformat(last_sent_text) if last_sent_text else None
            now = utc_now()
            if cooldown and last_sent and now - last_sent < timedelta(minutes=cooldown):
                status, detail = "rate_limited", f"Đã giới hạn tần suất ({cooldown} phút)"
            else:
                try:
                    tone = "alert" if kind in {"temperature_high", "soil_dry", "blynk_offline"} else "success"
                    content = "".join(f"<p style='margin:0 0 12px'>{html.escape(line)}</p>" for line in message.splitlines() if line.strip())
                    email_html = branded_email_html(title, content, tone)
                    status, detail = send_email(f"[Nha kinh] {title}", message, email_html)
                except Exception as exc:
                    status, detail = "failed", type(exc).__name__
                    log.warning("Email notification failed (%s)", type(exc).__name__)
                if status == "sent":
                    setting = session.get(AppSetting, "last_email_sent_at")
                    if setting is None:
                        session.add(AppSetting(key="last_email_sent_at", value=now.isoformat()))
                    else:
                        setting.value = now.isoformat()
        event.email_status = status
        if status == "failed":
            log.warning("Email notification failed: %s", detail)
        elif status in {"disabled", "rate_limited", "test_suppressed"}:
            log.info("Email skipped for %s (%s)", kind, status)
    else:
        event.email_status = "not_applicable"
    return event


def update_threshold_event(session: Session, sample: dict, kind: str, active: bool, title: str, message: str, source="blynk"):
    active_event = session.scalar(
        select(Event).where(Event.kind == kind, Event.source == source, Event.resolved_at.is_(None)).order_by(desc(Event.recorded_at)).limit(1)
    )
    if active and active_event is None:
        record_event(session, kind, title, message, source=source)
    elif not active and active_event is not None:
        active_event.resolved_at = utc_now()
        record_event(session, f"{kind}_recovered", f"Đã phục hồi: {title}", message, email=True, source=source)


def save_sample(payload: dict, source: str) -> dict:
    values = normalize_sample(payload, source)
    with Session(engine) as session:
        sample = Sample(**values)
        session.add(sample)

        # Test samples are isolated from real alerts and never drive notification emails.
        if source == "blynk" and values["temperature"] is not None:
            temp_high = values["temperature"] > values["temp_threshold"]
            update_threshold_event(
                session,
                values,
                "temperature_high",
                temp_high,
                "Cảnh báo nhiệt độ cao" if temp_high else "Nhiệt độ đã phục hồi",
                f"Nhiệt độ {values['temperature']:.1f} °C; ngưỡng {values['temp_threshold']:.1f} °C. Quạt {'bật' if values['fan'] else 'tắt'}.",
            )
        if source == "blynk" and values["soil_moisture"] is not None:
            soil_dry = values["soil_moisture"] < values["soil_threshold"]
            update_threshold_event(
                session,
                values,
                "soil_dry",
                soil_dry,
                "Cảnh báo đất khô" if soil_dry else "Độ ẩm đất đã phục hồi",
                f"Độ ẩm đất {values['soil_moisture']:.0f}%; ngưỡng {values['soil_threshold']:.0f}%. Bơm {'bật' if values['pump'] else 'tắt'}.",
            )
        session.commit()
        session.refresh(sample)
        result = serialize_sample(sample)
    if source == "blynk":
        with status_lock:
            runtime_status["source"] = "Blynk Cloud"
            runtime_status["last_success"] = as_utc_string(utc_now())
            runtime_status["last_error"] = None
    return result


def serialize_sample(sample: Sample | None):
    if sample is None:
        return None
    return {
        "id": sample.id,
        "time": as_utc_string(sample.recorded_at),
        "temperature": sample.temperature,
        "humidity": sample.humidity,
        "soilMoisture": sample.soil_moisture,
        "fan": sample.fan,
        "pump": sample.pump,
        "buzzer": sample.buzzer,
        "autoMode": sample.auto_mode,
        "tempThreshold": sample.temp_threshold,
        "soilThreshold": sample.soil_threshold,
        "systemStatus": sample.system_status,
        "source": sample.source,
    }


def poll_blynk_once():
    token = blynk_token()
    if not token:
        return
    base_url = os.getenv("BLYNK_BASE_URL", "https://blynk.cloud").rstrip("/")
    response = requests.get(
        f"{base_url}/external/api/getAll",
        params={"token": token},
        timeout=10,
    )
    response.raise_for_status()
    payload = response.json()
    if isinstance(payload, dict) and "error" in payload:
        raise ValueError("Blynk API returned an error; check device token and server address.")
    save_sample(payload, "blynk")
    with Session(engine) as session:
        offline = session.scalar(
            select(Event).where(Event.kind == "blynk_offline", Event.source == "blynk", Event.resolved_at.is_(None)).limit(1)
        )
        if offline is not None:
            offline.resolved_at = utc_now()
            record_event(session, "blynk_online", "Đã kết nối lại Blynk", "Dashboard đọc dữ liệu Blynk trở lại bình thường.")
            session.commit()


def mark_cloud_offline(error: Exception):
    with status_lock:
        runtime_status["last_error"] = "Không đọc được Blynk Cloud. Kiểm tra token, mạng và địa chỉ server."
    log.warning("Blynk poll failed (%s)", type(error).__name__)
    with Session(engine) as session:
        active = session.scalar(
            select(Event).where(Event.kind == "blynk_offline", Event.source == "blynk", Event.resolved_at.is_(None)).limit(1)
        )
        if active is None:
            record_event(session, "blynk_offline", "Mất kết nối Blynk", runtime_status["last_error"])
            session.commit()


def poll_loop():
    interval = max(5, int(os.getenv("BLYNK_POLL_SECONDS", "10")))
    while True:
        try:
            poll_blynk_once()
        except Exception as exc:  # Never log request URLs, which contain the private device token.
            mark_cloud_offline(exc)
        time.sleep(interval)


def start_poller():
    global poller_started
    if not blynk_token():
        return
    with poller_lock:
        if poller_started:
            return
        threading.Thread(target=poll_loop, name="blynk-poller", daemon=True).start()
        poller_started = True


def csrf_token() -> str:
    token = session.get("csrf_token")
    if not token:
        token = secrets.token_urlsafe(32)
        session["csrf_token"] = token
    return token


@app.context_processor
def inject_security_context():
    return {
        "csrf_token": csrf_token,
        "dashboard_username": os.getenv("DASHBOARD_USER", "greenhouse"),
        "auth_enabled": bool(os.getenv("DASHBOARD_PASSWORD", "")),
    }


@app.before_request
def protect_dashboard():
    if request.path in {"/healthz", "/login", "/api/ingest"}:
        return None
    password = os.getenv("DASHBOARD_PASSWORD", "")
    if not password:
        return None
    if not session.get("authenticated"):
        if request.path.startswith("/api/"):
            return jsonify({"error": "Đăng nhập để tiếp tục."}), 401
        return redirect(url_for("login"))
    if request.method in {"POST", "PUT", "PATCH", "DELETE"}:
        expected = session.get("csrf_token", "")
        provided = request.headers.get("X-CSRF-Token", "") or request.form.get("csrf_token", "")
        if not expected or not hmac.compare_digest(expected, provided):
            return jsonify({"error": "Yêu cầu không hợp lệ. Tải lại trang rồi thử lại."}), 400


@app.route("/login", methods=["GET", "POST"])
def login():
    if not os.getenv("DASHBOARD_PASSWORD", ""):
        return redirect(url_for("index"))
    if session.get("authenticated"):
        return redirect(url_for("index"))
    error = ""
    if request.method == "POST":
        remote = request.remote_addr or "unknown"
        now_epoch = time.time()
        with login_attempts_lock:
            attempts = [attempt for attempt in login_attempts.get(remote, []) if now_epoch - attempt < 900]
            if len(attempts) >= 8:
                login_attempts[remote] = attempts
                return render_template("login.html", error="Bạn thử đăng nhập quá nhiều lần. Hãy đợi 15 phút rồi thử lại."), 429
        token = session.get("csrf_token", "")
        provided = request.form.get("csrf_token", "")
        user = request.form.get("username", "")
        password = request.form.get("password", "")
        valid_user = hmac.compare_digest(user, os.getenv("DASHBOARD_USER", "greenhouse"))
        valid_password = hmac.compare_digest(password, os.getenv("DASHBOARD_PASSWORD", ""))
        valid_csrf = bool(token and hmac.compare_digest(token, provided))
        if valid_user and valid_password and valid_csrf:
            with login_attempts_lock:
                login_attempts.pop(remote, None)
            session.clear()
            session.permanent = True
            session["authenticated"] = True
            session["username"] = user
            csrf_token()
            return redirect(url_for("index"))
        with login_attempts_lock:
            login_attempts[remote] = attempts + [now_epoch]
        error = "Tên đăng nhập hoặc mật khẩu không đúng."
    return render_template("login.html", error=error)


@app.post("/logout")
def logout():
    session.clear()
    return redirect(url_for("login"))


@app.get("/")
def index():
    return render_template("index.html")


@app.get("/healthz")
def healthz():
    return jsonify({"ok": True})


@app.get("/api/live")
def api_live():
    with Session(engine) as session:
        sample_query = select(Sample)
        if blynk_token():
            sample_query = sample_query.where(Sample.source == "blynk")
        latest = session.scalar(sample_query.order_by(desc(Sample.recorded_at)).limit(1))
        active_count = session.scalar(select(func.count()).select_from(Event).where(Event.source == "blynk", Event.resolved_at.is_(None))) or 0
    with status_lock:
        link = dict(runtime_status)
    last_success = link.get("last_success")
    if last_success:
        latest_dt = datetime.fromisoformat(last_success)
        link["connected"] = datetime.now(timezone.utc) - latest_dt <= timedelta(seconds=max(45, int(os.getenv("BLYNK_POLL_SECONDS", "10")) * 4))
    else:
        link["connected"] = False
    return jsonify({"sample": serialize_sample(latest), "connection": link, "activeAlerts": active_count})


@app.get("/api/history")
def api_history():
    try:
        hours = max(1, min(168, int(request.args.get("hours", "24"))))
    except ValueError:
        hours = 24
    cutoff = utc_now() - timedelta(hours=hours)
    source_filter = request.args.get("source", "blynk" if blynk_token() else "all")
    with Session(engine) as session:
        query = select(Sample).where(Sample.recorded_at >= cutoff)
        if source_filter in {"blynk", "test/post"}:
            query = query.where(Sample.source == source_filter)
        samples = session.scalars(query.order_by(Sample.recorded_at).limit(3000)).all()
    return jsonify([serialize_sample(item) for item in samples])


@app.get("/api/events")
def api_events():
    try:
        limit = max(1, min(200, int(request.args.get("limit", "50"))))
    except ValueError:
        limit = 50
    source_filter = request.args.get("source", "blynk")
    with Session(engine) as session:
        query = select(Event)
        if source_filter in {"blynk", "test/post", "legacy"}:
            query = query.where(Event.source == source_filter)
        events = session.scalars(query.order_by(desc(Event.recorded_at)).limit(limit)).all()
    return jsonify([
        {
            "id": item.id,
            "time": as_utc_string(item.recorded_at),
            "resolvedAt": as_utc_string(item.resolved_at),
            "kind": item.kind,
            "source": item.source,
            "title": item.title,
            "message": item.message,
            "emailStatus": item.email_status,
        }
        for item in events
    ])


def dispatch_daily_report(report_day: date, force: bool = False) -> tuple[str, str]:
    configured, provider = email_configuration()
    if not configured:
        return "not_configured", provider
    settings = read_settings()
    if not settings["emailEnabled"]:
        return "disabled", "Email đang tắt trong Cài đặt thông báo."

    with report_lock:
        now = utc_now()
        with Session(engine) as session:
            last_sent_text = setting_value(session, "last_email_sent_at")
            last_sent = datetime.fromisoformat(last_sent_text) if last_sent_text else None
            cooldown = settings["emailCooldownMinutes"]
            if cooldown and last_sent and now - last_sent < timedelta(minutes=cooldown):
                return "rate_limited", f"Email đang giới hạn tần suất {cooldown} phút; thử lại sau."
        with Session(engine) as session:
            record = session.get(DailyReportDispatch, report_day.isoformat())
            retry_after = timedelta(minutes=5)
            if record and record.status == "sent" and not force:
                return "already_sent", "Báo cáo ngày này đã được gửi."
            if record and record.status == "sending" and now - record.attempted_at < timedelta(minutes=15) and not force:
                return "sending", "Báo cáo đang được gửi hoặc vừa được xử lý."
            if record and record.status == "failed" and now - record.attempted_at < retry_after and not force:
                return "failed", record.detail or "Sẽ thử gửi lại sau."
            if record is None:
                record = DailyReportDispatch(report_date=report_day.isoformat(), attempted_at=now, status="sending", detail="")
                session.add(record)
            else:
                record.attempted_at = now
                record.status = "sending"
                record.detail = ""
            session.commit()

        summary = build_daily_summary(report_day)
        body, html_body = summary_email_content(summary)
        report_attachment = {
            "filename": f"greenhouse-report-{report_day.isoformat()}.csv",
            "content": build_daily_csv(report_day, summary),
            "content_type": "text/csv",
        }
        try:
            status, detail = send_email(
                f"[Nhà kính] Báo cáo tổng hợp {report_day.isoformat()}",
                body,
                html_body,
                attachments=[report_attachment],
            )
        except Exception as exc:
            status, detail = "failed", f"Lỗi gửi email ({type(exc).__name__})"
            log.warning("Daily report email failed (%s)", type(exc).__name__)
        with Session(engine) as session:
            record = session.get(DailyReportDispatch, report_day.isoformat())
            if record:
                record.status = "sent" if status == "sent" else "failed"
                record.sent_at = utc_now() if status == "sent" else None
                record.detail = detail[:240]
            if status == "sent":
                last_sent = session.get(AppSetting, "last_email_sent_at")
                if last_sent is None:
                    session.add(AppSetting(key="last_email_sent_at", value=utc_now().isoformat()))
                else:
                    last_sent.value = utc_now().isoformat()
            session.commit()
        return status, detail


@app.get("/api/summary")
def api_summary():
    raw_day = request.args.get("date", datetime.now(local_timezone()).date().isoformat())
    try:
        report_day = date.fromisoformat(raw_day)
    except ValueError:
        return jsonify({"error": "Ngày không hợp lệ; dùng YYYY-MM-DD."}), 400
    source_filter = request.args.get("source", "blynk")
    return jsonify(build_daily_summary(report_day, source_filter))


@app.get("/api/report.csv")
def api_report_csv():
    raw_day = request.args.get("date", datetime.now(local_timezone()).date().isoformat())
    try:
        report_day = date.fromisoformat(raw_day)
    except ValueError:
        return jsonify({"error": "Ngày không hợp lệ; dùng YYYY-MM-DD."}), 400
    source_filter = request.args.get("source", "blynk")
    if source_filter not in {"blynk", "test/post", "all"}:
        return jsonify({"error": "Nguồn dữ liệu không hợp lệ."}), 400
    summary = build_daily_summary(report_day, source_filter)
    content = build_daily_csv(report_day, summary)
    filename = f"greenhouse-report-{report_day.isoformat()}.csv"
    return Response(
        content,
        content_type="text/csv; charset=utf-8",
        headers={"Content-Disposition": f'attachment; filename="{filename}"'},
    )


@app.post("/api/daily-report")
def api_daily_report():
    payload = request.get_json(silent=True) or {}
    raw_day = payload.get("date", datetime.now(local_timezone()).date().isoformat())
    try:
        report_day = date.fromisoformat(raw_day)
    except (TypeError, ValueError):
        return jsonify({"status": "invalid_date", "message": "Ngày không hợp lệ; dùng YYYY-MM-DD."}), 400
    status, detail = dispatch_daily_report(report_day, force=True)
    code = 200 if status == "sent" else (503 if status in {"not_configured", "disabled"} else 429 if status in {"rate_limited", "already_sent", "sending"} else 502)
    return jsonify({"status": status, "message": detail, "reportDate": report_day.isoformat()}), code


@app.get("/api/notifications")
def api_notifications():
    cursor = utc_now()
    if request.args.get("bootstrap") == "1":
        return jsonify({"cursor": as_utc_string(cursor), "items": []})
    raw_since = request.args.get("since", "")
    try:
        since = datetime.fromisoformat(raw_since.replace("Z", "+00:00"))
        if since.tzinfo is not None:
            since = since.astimezone(timezone.utc).replace(tzinfo=None)
    except ValueError:
        return jsonify({"error": "Mốc thời gian thông báo không hợp lệ."}), 400

    with Session(engine) as session:
        events = session.scalars(
            select(Event).where(
                Event.source == "blynk",
                Event.recorded_at > since,
                Event.recorded_at <= cursor,
            ).order_by(Event.recorded_at).limit(100)
        ).all()
        reports = session.scalars(select(DailyReportDispatch).where(
            ((DailyReportDispatch.status == "sent") & (DailyReportDispatch.sent_at > since) & (DailyReportDispatch.sent_at <= cursor)) |
            ((DailyReportDispatch.status == "failed") & (DailyReportDispatch.attempted_at > since) & (DailyReportDispatch.attempted_at <= cursor))
        ).order_by(DailyReportDispatch.attempted_at).limit(30)).all()

    items = [{
        "key": f"event:{event.id}",
        "type": "event",
        "time": as_utc_string(event.recorded_at),
        "kind": event.kind,
        "title": event.title,
        "message": event.message,
        "emailStatus": event.email_status,
    } for event in events]
    for report in reports:
        sent = report.status == "sent"
        happened_at = report.sent_at if sent else report.attempted_at
        items.append({
            "key": f"report:{report.report_date}",
            "type": "report",
            "time": as_utc_string(happened_at),
            "title": "Đã gửi báo cáo ngày" if sent else "Gửi báo cáo ngày thất bại",
            "message": f"{report.report_date} · {report.detail}",
            "emailStatus": report.status,
        })
    items.sort(key=lambda item: item["time"] or "")
    return jsonify({"cursor": as_utc_string(cursor), "items": items})


@app.get("/api/notification-settings")
def api_notification_settings():
    configured, provider = email_configuration()
    return jsonify({**read_settings(), "emailConfigured": configured, "provider": provider})


@app.post("/api/notification-settings")
def api_update_notification_settings():
    payload = request.get_json(silent=True) or {}
    try:
        cooldown = int(payload.get("emailCooldownMinutes"))
    except (TypeError, ValueError):
        return jsonify({"error": "Khoảng nghỉ email phải là số phút."}), 400
    if not 0 <= cooldown <= 1440:
        return jsonify({"error": "Khoảng nghỉ email từ 0 đến 1440 phút."}), 400
    report_time = str(payload.get("dailyReportTime", "20:00"))
    try:
        datetime.strptime(report_time, "%H:%M")
    except ValueError:
        return jsonify({"error": "Giờ báo cáo dùng định dạng HH:MM."}), 400
    values = {
        "email_enabled": "true" if payload.get("emailEnabled") is True else "false",
        "email_cooldown_minutes": str(cooldown),
        "daily_report_enabled": "true" if payload.get("dailyReportEnabled") is True else "false",
        "daily_report_time": report_time,
    }
    with Session(engine) as session:
        for key, value in values.items():
            row = session.get(AppSetting, key)
            if row is None:
                session.add(AppSetting(key=key, value=value))
            else:
                row.value = value
        session.commit()
    return jsonify(read_settings())


@app.post("/api/ingest")
def api_ingest():
    expected_key = os.getenv("INGEST_API_KEY", "")
    if expected_key and not hmac.compare_digest(request.headers.get("X-API-Key", ""), expected_key):
        return jsonify({"error": "Unauthorized"}), 401
    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"error": "Expected a JSON object"}), 400
    try:
        saved = save_sample(payload, "test/post").copy()
    except ValueError as exc:
        return jsonify({"error": str(exc)}), 400
    return jsonify({"ok": True, "saved": saved}), 201


@app.post("/api/test-email")
def api_test_email():
    settings = read_settings()
    if not settings["emailEnabled"]:
        return jsonify({"status": "disabled", "provider": email_configuration()[1], "message": "Email đang tắt trên dashboard."}), 503
    try:
        with Session(engine) as session:
            last_sent_text = setting_value(session, "last_email_sent_at")
        last_sent = datetime.fromisoformat(last_sent_text) if last_sent_text else None
        cooldown = settings["emailCooldownMinutes"]
        if cooldown and last_sent and utc_now() - last_sent < timedelta(minutes=cooldown):
            return jsonify({"status": "rate_limited", "provider": email_configuration()[1], "message": f"Email đang giới hạn tần suất {cooldown} phút."}), 429
        status, detail = send_email(
            "[Nha kinh] Email kiem tra",
            "Dashboard nha kinh da gui email kiem tra thanh cong. Neu ban doc duoc thu nay, cau hinh email dang hoat dong.",
            branded_email_html(
                "Email kiểm tra thành công",
                "<p>Dashboard đã gửi email qua cấu hình hiện tại.</p><p>Nếu bạn nhận được thư này, kết nối email đang hoạt động.</p>",
                "success",
                "KIỂM TRA KẾT NỐI EMAIL",
            ),
        )
        if status == "sent":
            with Session(engine) as session:
                row = session.get(AppSetting, "last_email_sent_at")
                if row is None:
                    session.add(AppSetting(key="last_email_sent_at", value=utc_now().isoformat()))
                else:
                    row.value = utc_now().isoformat()
                session.commit()
    except Exception as exc:
        log.warning("Test email failed (%s)", type(exc).__name__)
        status, detail = "failed", f"Email provider error ({type(exc).__name__})"
    code = 200 if status == "sent" else (503 if status == "not_configured" else 502)
    return jsonify({"status": status, "provider": email_configuration()[1], "message": detail}), code


@app.post("/api/setpoints")
def api_setpoints():
    if not blynk_token():
        return jsonify({"error": "Blynk token is not configured on this server"}), 503
    payload = request.get_json(silent=True) or {}
    temp = number(payload.get("temperature"))
    soil = number(payload.get("soilMoisture"))
    if temp is None or not 15 <= temp <= 60:
        return jsonify({"error": "Temperature threshold must be between 15 and 60 °C"}), 400
    if soil is None or not 5 <= soil <= 95:
        return jsonify({"error": "Soil moisture threshold must be between 5 and 95%"}), 400

    base_url = os.getenv("BLYNK_BASE_URL", "https://blynk.cloud").rstrip("/")
    token = blynk_token()
    try:
        for pin_name, value in (("v7", temp), ("v8", int(soil))):
            response = requests.get(
                f"{base_url}/external/api/update",
                params={"token": token, pin_name: value},
                timeout=10,
            )
            response.raise_for_status()
            if response.text.strip().startswith("{") and "error" in response.text.lower():
                raise ValueError("Blynk rejected the threshold update")
    except Exception as exc:
        log.warning("Blynk setpoint update failed (%s)", type(exc).__name__)
        return jsonify({"error": "Could not update Blynk V7/V8. Check token and datastreams."}), 502
    return jsonify({"ok": True, "temperature": temp, "soilMoisture": int(soil)})


@app.get("/api/config")
def api_config():
    configured, provider = email_configuration()
    settings = read_settings()
    return jsonify({
        "blynkConfigured": bool(blynk_token()),
        "emailConfigured": configured,
        "emailProvider": provider,
        "dailyReportEnabled": settings["dailyReportEnabled"],
        "dailyReportTime": settings["dailyReportTime"],
        "reportTimezone": os.getenv("REPORT_TIMEZONE", "Asia/Ho_Chi_Minh"),
        "authEnabled": bool(os.getenv("DASHBOARD_PASSWORD", "")),
        "pollSeconds": max(5, int(os.getenv("BLYNK_POLL_SECONDS", "10"))),
        "persistentHistory": database_url.startswith("postgresql"),
    })


start_poller()


def daily_report_loop():
    while True:
        try:
            settings = read_settings()
            if settings["dailyReportEnabled"]:
                now = datetime.now(local_timezone())
                target_hour, target_minute = map(int, settings["dailyReportTime"].split(":"))
                if (now.hour, now.minute) >= (target_hour, target_minute):
                    dispatch_daily_report(now.date())
        except Exception as exc:
            log.warning("Daily report scheduler error (%s)", type(exc).__name__)
        time.sleep(30)


threading.Thread(target=daily_report_loop, name="daily-report-scheduler", daemon=True).start()

if __name__ == "__main__":
    app.run(host="0.0.0.0" if os.getenv("RENDER") else "127.0.0.1", port=int(os.getenv("PORT", "5000")), debug=False, use_reloader=False)
