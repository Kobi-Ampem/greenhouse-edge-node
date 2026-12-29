"""A local MQTT 3.1.1 broker for tests and demos (amqtt), when Mosquitto is not installed.

python -m ingest.broker 1883
"""
import asyncio
import sys

from amqtt.broker import Broker


def config(port: int) -> dict:
    return {"listeners": {"default": {"type": "tcp", "bind": f"127.0.0.1:{port}"}},
            "plugins": {"amqtt.plugins.authentication.AnonymousAuthPlugin": {"allow_anonymous": True}}}


async def serve(port: int) -> None:
    broker = Broker(config(port))
    await broker.start()
    await asyncio.Event().wait()


if __name__ == "__main__":
    asyncio.run(serve(int(sys.argv[1]) if len(sys.argv) > 1 else 1883))
