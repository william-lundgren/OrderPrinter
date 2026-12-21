"""MQTT connection to the broker: publishes receipts and receives the Pico's status reports."""

import paho.mqtt.client as paho

from backend import config
from backend.models import Order
from backend.receipt import build_receipt

ORDER_PREFIX = "printer/orders/"
STATUS_PREFIX = "printer/status/"

# Paper sensor status byte (DLE EOT 4) reported by the Pico, as two hex characters
STATUS_RESULTS = {
    "12": "printed",
    "1E": "printed",  # paper running low
    "72": "failed:paper_out",
    "00": "failed:printer_not_responding",
    "DUP": "printed",  # the Pico had already printed it and skipped the retry
}

# Temporary in-memory store until the sheet is connected
statuses: dict[str, str] = {}  # order ID -> "sent", "printed" or "failed:..."


def status_to_result(status: str) -> str:
    return STATUS_RESULTS.get(status.upper(), f"failed:error_{status}")


def on_connect(client, userdata, flags, reason_code, properties):
    # Subscribing on every connect also covers reconnects
    client.subscribe(STATUS_PREFIX + "#", qos=1)


def on_status(client, userdata, message):
    order_id = message.topic.removeprefix(STATUS_PREFIX)
    statuses[order_id] = status_to_result(message.payload.decode())


client = paho.Client(
    paho.CallbackAPIVersion.VERSION2,
    client_id=config.MQTT_CLIENT_ID,
    clean_session=False,
)
client.on_connect = on_connect
client.on_message = on_status


def start():
    missing = [name for name in ("MQTT_HOST", "MQTT_PASSWORD") if not getattr(config, name)]
    if missing:
        raise RuntimeError(f"Set these environment variables first: {', '.join(missing)}")

    client.username_pw_set(config.MQTT_USER, config.MQTT_PASSWORD)
    client.tls_set(ca_certs=str(config.MQTT_CA_CERT))
    client.connect_async(config.MQTT_HOST, config.MQTT_PORT)  # keeps retrying if the broker is down
    client.loop_start()


def stop():
    client.loop_stop()
    client.disconnect()


def publish_order(order: Order) -> bool:
    """Builds and publishes the receipt unless the printer has already reported it as printed."""
    if statuses.get(order.id) == "printed":
        return False
    statuses[order.id] = "sent"
    client.publish(ORDER_PREFIX + order.id, build_receipt(order), qos=1)
    return True
