"""Send an application image using ArduinoOTA's SHA-256 authentication."""

import hashlib
from pathlib import Path
import runpy
import socket
import sys
from concurrent.futures import ThreadPoolExecutor
from contextlib import suppress


def send_image(connection, data):
    image = memoryview(data)
    for offset in range(0, len(image), 65536):
        connection.sendall(image[offset:offset + 65536])


def upload(tool, address, image, password):
    espota = runpy.run_path(tool)
    port = 3232
    data = image.read_bytes()
    digest = hashlib.md5(data).hexdigest()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route, socket.socket() as listener:
        route.connect((address, port))
        source = route.getsockname()[0]
        listener.bind((source, 0))
        listener.listen(1)
        listener.settimeout(20)
        local_port = listener.getsockname()[1]
        message = f"{espota['FLASH']} {local_port} {len(data)} {digest}\n"
        route.settimeout(4)
        for _ in range(5):
            route.send(message.encode("ascii"))
            try:
                challenge = route.recv(80).decode("ascii")
                break
            except TimeoutError:
                continue
        else:
            raise RuntimeError("No OTA response from the ESP32")
        if not challenge.startswith("AUTH ") or len(challenge.strip()) != 69:
            raise RuntimeError("Expected an authenticated SHA-256 ArduinoOTA endpoint")
        ok, error = espota["authenticate"](
            address, port, password, False, False, str(image), len(data), digest, challenge.split()[1]
        )
        if not ok:
            raise RuntimeError(f"OTA authentication failed: {error}")

        print("Authenticated. Transferring firmware.", flush=True)
        connection, peer = listener.accept()
        with connection:
            if peer[0] != address:
                raise RuntimeError("Unexpected OTA callback address")
            connection.settimeout(40)
            # ArduinoOTA reads up to 1460 bytes at a time. Drain its progress
            # acknowledgements while sending so each write needs no round trip.
            with ThreadPoolExecutor(max_workers=1) as pool:
                sending = pool.submit(send_image, connection, data)
                trailing = b""
                try:
                    while response := connection.recv(1024):
                        if b"OK" in trailing + response:
                            sending.result()
                            print("Firmware verified. ESP32 is restarting.", flush=True)
                            return
                        trailing = response[-1:]
                finally:
                    with suppress(OSError):
                        connection.shutdown(socket.SHUT_RDWR)
                sending.result()
        raise RuntimeError("ESP32 closed the connection before verifying the image")


if __name__ == "__main__":
    tool, address, filename = sys.argv[1:]
    password = sys.stdin.buffer.read().decode("utf-8").rstrip("\r\n")
    upload(tool, address, Path(filename), password)
