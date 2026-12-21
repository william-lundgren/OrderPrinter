import secrets
from contextlib import asynccontextmanager
from typing import Annotated

from fastapi import Depends, FastAPI, HTTPException, Security
from fastapi.security import APIKeyHeader

from backend import config, mqtt
from backend.models import Order

# Temporary in-memory store until the sheet is connected
orders: dict[str, Order] = {}

api_key_header = APIKeyHeader(name="X-API-Key", auto_error=False)


def require_api_key(key: Annotated[str | None, Security(api_key_header)]):
    # compare_digest takes the same time for every wrong key, so the key can't be guessed by timing
    if not key or not secrets.compare_digest(key, config.ORDER_API_KEY):
        raise HTTPException(status_code=401, detail="Missing or wrong API key")


@asynccontextmanager
async def lifespan(app: FastAPI):
    if not config.ORDER_API_KEY:
        raise RuntimeError("Set the ORDER_API_KEY environment variable first")
    mqtt.start()
    yield
    mqtt.stop()


app = FastAPI(lifespan=lifespan, dependencies=[Depends(require_api_key)])


@app.get("/")
def read_root():
    return {"Hello": "World"}


@app.post("/printer/order")
def push_order(order: Order):
    # A resent order with the same ID is stored once; publish_order skips it if already printed
    orders.setdefault(order.id, order)
    published = mqtt.publish_order(orders[order.id])
    return {"id": order.id, "status": mqtt.statuses.get(order.id), "published": published}


@app.get("/printer/order/{order_id}")
def read_order(order_id: str):
    order = orders.get(order_id)
    if order is None:
        raise HTTPException(status_code=404, detail="Order not found")
    return {**order.model_dump(), "status": mqtt.statuses.get(order_id)}


def run():
    import uvicorn

    uvicorn.run("backend.main:app", host="127.0.0.1", port=8000)


def dev():
    import uvicorn

    uvicorn.run("backend.main:app", host="127.0.0.1", port=8000, reload=True)
