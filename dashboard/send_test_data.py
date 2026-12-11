"""Post a sample greenhouse reading to the dashboard's local/test receiver."""

import argparse
import os

import requests
from requests.auth import HTTPBasicAuth
from dotenv import load_dotenv

load_dotenv(os.path.join(os.path.dirname(__file__), ".env"))

CASES = {
    "normal": {
        "temperature": 28.0, "humidity": 73.0, "soilMoisture": 58,
        "fan": 0, "pump": 0, "buzzer": 0, "autoMode": 1,
        "tempThreshold": 32, "soilThreshold": 40,
        "systemStatus": "TU DONG | Moi truong on dinh",
    },
    "temperature-high": {
        "temperature": 37.5, "humidity": 73.0, "soilMoisture": 58,
        "fan": 1, "pump": 0, "buzzer": 1, "autoMode": 1,
        "tempThreshold": 32, "soilThreshold": 40,
        "systemStatus": "TU DONG | Nhiet do vuot nguong",
    },
    "soil-dry": {
        "temperature": 28.0, "humidity": 68.0, "soilMoisture": 30,
        "fan": 0, "pump": 1, "buzzer": 1, "autoMode": 1,
        "tempThreshold": 32, "soilThreshold": 40,
        "systemStatus": "TU DONG | Dat kho - Dang tuoi",
    },
    "recovery": {
        "temperature": 29.0, "humidity": 72.0, "soilMoisture": 62,
        "fan": 0, "pump": 0, "buzzer": 0, "autoMode": 1,
        "tempThreshold": 32, "soilThreshold": 40,
        "systemStatus": "TU DONG | Moi truong on dinh",
    },
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://127.0.0.1:5000", help="Dashboard base URL")
    parser.add_argument("--case", choices=CASES, default="temperature-high")
    parser.add_argument("--api-key", default=os.getenv("INGEST_API_KEY", ""))
    args = parser.parse_args()
    headers = {"Content-Type": "application/json"}
    password = os.getenv("DASHBOARD_PASSWORD", "")
    username = os.getenv("DASHBOARD_USER", "greenhouse")
    auth = HTTPBasicAuth(username, password) if password else None
    if args.api_key:
        headers["X-API-Key"] = args.api_key
    response = requests.post(
        args.url.rstrip("/") + "/api/ingest",
        json=CASES[args.case],
        headers=headers,
        auth=auth,
        timeout=10,
    )
    print(f"HTTP {response.status_code}")
    print(response.text)
    response.raise_for_status()


if __name__ == "__main__":
    main()
