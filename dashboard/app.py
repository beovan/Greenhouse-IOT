import hmac
import logging
import os
import threading
import time
from datetime import datetime, timedelta, timezone
from email.message import EmailMessage
from pathlib import Path

import requests
from dotenv import load_dotenv
from flask import Flask, Response, jsonify, render_template, request
from sqlalchemy import Boolean, DateTime, Float, Integer, String, Text, create_engine, desc, func, select
from sqlalchemy.orm import DeclarativeBase, Mapped, Session, mapped_column


load_dotenv(Path(__file__).resolve().parent / ".env")
logging.basicConfig(level=os.getenv("LOG_LEVEL", "INFO"))
log = logging.getLogger("greenhouse_dashboard")
app = Flask(__name__)

if os.getenv("RENDER") and not os.getenv("DASHBOARD_PASSWORD", "").strip():
    raise RuntimeError("Set DASHBOARD_PASSWORD in the hosting provider before exposing this dashboard.")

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
    title: Mapped[str] = mapped_column(String(120))
    message: Mapped[str] = mapped_column(Text)
    email_status: Mapped[str] = mapped_column(String(40), default="not_configured")


Base.metadata.create_all(engine)

status_lock = threading.Lock()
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


def utc_now() -> datetime:
    return datetime.now(timezone.utc).replace(tzinfo=None)


def as_utc_string(value: datetime | None) -> str | None:
    return value.replace(tzinfo=timezone.utc).isoformat() if value else None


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


def send_email(subject: str, body: str) -> tuple[str, str]:
    to_addresses = [item.strip() for item in os.getenv("EMAIL_TO", "").split(",") if item.strip()]
    if not to_addresses:
        return "not_configured", "EMAIL_TO is empty"

    resend_key = os.getenv("RESEND_API_KEY", "")
    if resend_key:
        response = requests.post(
            "https://api.resend.com/emails",
            headers={"Authorization": f"Bearer {resend_key}"},
            json={
                "from": os.getenv("EMAIL_FROM", "Greenhouse <onboarding@resend.dev>"),
                "to": to_addresses,
                "subject": subject,
                "text": body,
            },
            timeout=12,
        )
        if response.ok:
            return "sent", "Email sent through Resend"
        log.warning("Resend rejected email with HTTP %s", response.status_code)
        return "failed", f"Email provider returned HTTP {response.status_code}"

    smtp_host = os.getenv("SMTP_HOST", "")
    smtp_user = os.getenv("SMTP_USERNAME", "")
    smtp_password = os.getenv("SMTP_PASSWORD", "")
    if not (smtp_host and smtp_user and smtp_password):
        return "not_configured", "Set Resend or SMTP environment variables"

    import smtplib

    message = EmailMessage()
    message["From"] = os.getenv("EMAIL_FROM", smtp_user)
    message["To"] = ", ".join(to_addresses)
    message["Subject"] = subject
    message.set_content(body)
    port = int(os.getenv("SMTP_PORT", "587"))
    with smtplib.SMTP(smtp_host, port, timeout=12) as client:
        client.ehlo()
        if os.getenv("SMTP_USE_TLS", "true").lower() != "false":
            client.starttls()
            client.ehlo()
        client.login(smtp_user, smtp_password)
        client.send_message(message)
    return "sent", "Email sent through SMTP"


def record_event(session: Session, kind: str, title: str, message: str, email=True) -> Event:
    event = Event(recorded_at=utc_now(), kind=kind, title=title, message=message)
    session.add(event)
    session.flush()
    if email:
        try:
            status, detail = send_email(f"[Nha kinh] {title}", message)
        except Exception as exc:
            status, detail = "failed", type(exc).__name__
            log.warning("Email notification failed (%s)", type(exc).__name__)
        event.email_status = status
        if status == "failed":
            log.warning("Email notification failed: %s", detail)
    else:
        event.email_status = "not_applicable"
    return event


def update_threshold_event(session: Session, sample: dict, kind: str, active: bool, title: str, message: str):
    active_event = session.scalar(
        select(Event).where(Event.kind == kind, Event.resolved_at.is_(None)).order_by(desc(Event.recorded_at)).limit(1)
    )
    if active and active_event is None:
        record_event(session, kind, title, message)
    elif not active and active_event is not None:
        active_event.resolved_at = utc_now()
        record_event(session, f"{kind}_recovered", f"Đã phục hồi: {title}", message, email=True)


def save_sample(payload: dict, source: str) -> dict:
    values = normalize_sample(payload, source)
    with Session(engine) as session:
        sample = Sample(**values)
        session.add(sample)

        if values["temperature"] is not None:
            temp_high = values["temperature"] > values["temp_threshold"]
            update_threshold_event(
                session,
                values,
                "temperature_high",
                temp_high,
                "Cảnh báo nhiệt độ cao" if temp_high else "Nhiệt độ đã phục hồi",
                f"Nhiệt độ {values['temperature']:.1f} °C; ngưỡng {values['temp_threshold']:.1f} °C. Quạt {'bật' if values['fan'] else 'tắt'}.",
            )
        if values["soil_moisture"] is not None:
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
    with status_lock:
        runtime_status["source"] = "Blynk Cloud" if source == "blynk" else "Test/local"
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
            select(Event).where(Event.kind == "blynk_offline", Event.resolved_at.is_(None)).limit(1)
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
            select(Event).where(Event.kind == "blynk_offline", Event.resolved_at.is_(None)).limit(1)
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


@app.before_request
def protect_dashboard():
    if request.path == "/healthz":
        return None
    password = os.getenv("DASHBOARD_PASSWORD", "")
    if not password:
        return None
    auth = request.authorization
    username = os.getenv("DASHBOARD_USER", "greenhouse")
    if auth and auth.username == username and hmac.compare_digest(auth.password or "", password):
        return None
    return Response("Authentication required", 401, {"WWW-Authenticate": 'Basic realm="Greenhouse dashboard"'})


@app.get("/")
def index():
    return render_template("index.html")


@app.get("/healthz")
def healthz():
    return jsonify({"ok": True})


@app.get("/api/live")
def api_live():
    with Session(engine) as session:
        latest = session.scalar(select(Sample).order_by(desc(Sample.recorded_at)).limit(1))
        active_count = session.scalar(select(func.count()).select_from(Event).where(Event.resolved_at.is_(None))) or 0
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
    with Session(engine) as session:
        samples = session.scalars(
            select(Sample).where(Sample.recorded_at >= cutoff).order_by(Sample.recorded_at).limit(3000)
        ).all()
    return jsonify([serialize_sample(item) for item in samples])


@app.get("/api/events")
def api_events():
    try:
        limit = max(1, min(200, int(request.args.get("limit", "50"))))
    except ValueError:
        limit = 50
    with Session(engine) as session:
        events = session.scalars(select(Event).order_by(desc(Event.recorded_at)).limit(limit)).all()
    return jsonify([
        {
            "id": item.id,
            "time": as_utc_string(item.recorded_at),
            "resolvedAt": as_utc_string(item.resolved_at),
            "kind": item.kind,
            "title": item.title,
            "message": item.message,
            "emailStatus": item.email_status,
        }
        for item in events
    ])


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
    try:
        status, detail = send_email(
            "[Nha kinh] Email kiem tra",
            "Dashboard nha kinh da gui email kiem tra thanh cong. Neu ban doc duoc thu nay, cau hinh email dang hoat dong.",
        )
    except Exception as exc:
        log.warning("Test email failed (%s)", type(exc).__name__)
        status, detail = "failed", f"Email provider error ({type(exc).__name__})"
    code = 200 if status == "sent" else (503 if status == "not_configured" else 502)
    return jsonify({"status": status, "message": detail}), code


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
    return jsonify({
        "blynkConfigured": bool(blynk_token()),
        "emailConfigured": bool(os.getenv("RESEND_API_KEY", "")) or all(
            os.getenv(key, "") for key in ("SMTP_HOST", "SMTP_USERNAME", "SMTP_PASSWORD", "EMAIL_TO")
        ),
        "authEnabled": bool(os.getenv("DASHBOARD_PASSWORD", "")),
        "pollSeconds": max(5, int(os.getenv("BLYNK_POLL_SECONDS", "10"))),
        "persistentHistory": database_url.startswith("postgresql"),
    })


start_poller()

if __name__ == "__main__":
    app.run(host="0.0.0.0" if os.getenv("RENDER") else "127.0.0.1", port=int(os.getenv("PORT", "5000")), debug=False, use_reloader=False)
