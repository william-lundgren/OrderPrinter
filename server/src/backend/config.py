"""Settings read from environment variables."""

import os
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[3]  # the OrderPrinter folder

MQTT_HOST = os.environ.get("MQTT_HOST", "")
MQTT_PORT = int(os.environ.get("MQTT_PORT", "8883"))
MQTT_USER = os.environ.get("MQTT_USER", "backend")
MQTT_PASSWORD = os.environ.get("printer_backend_password", "")
MQTT_CA_CERT = Path(os.environ.get("MQTT_CA_CERT", PROJECT_ROOT / "emqxsl-ca.crt"))
MQTT_CLIENT_ID = "orderprinter-backend"  # must stay the same for the persistent session

ORDER_API_KEY = os.environ.get("ORDER_API_KEY", "")  # callers send it in the X-API-Key header
