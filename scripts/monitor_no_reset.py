"""Read ESP32-S3 native USB Serial/JTAG using Espressif's no-reset line order.

This avoids an intentional reset; real OS/driver behavior still needs validation.
No writes to the console, reset sequence, flashing or reconnect are performed.
Reference: esp-idf-monitor/base/serial_reader.py, open_serial(reset=False).
"""

import argparse
import datetime
import time


def open_monitor(port, serial_factory):
    connection = serial_factory(port=None, baudrate=115200, timeout=0.2)
    connection.port = port
    # Active-low pyserial convention: True is Espressif PIN_LOW.
    connection.rts = True
    connection.dtr = True
    try:
        connection.open()
        # Release RTS first; clearing DTR while RTS is asserted can reset the SoC.
        connection.rts = False
        connection.dtr = False
    except BaseException:
        connection.close()
        raise
    return connection


def main():
    import serial

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--log", required=True)
    parser.add_argument("--seconds", type=float, default=30)
    args = parser.parse_args()
    if not 0 < args.seconds <= 600:
        parser.error("--seconds must be between 0 and 600")
    connection = open_monitor(args.port, serial.Serial)
    try:
        deadline = time.monotonic() + args.seconds
        with open(args.log, "w") as log:
            while time.monotonic() < deadline:
                raw = connection.readline()
                if raw:
                    stamp = datetime.datetime.now(datetime.UTC).isoformat(
                        timespec="milliseconds"
                    )
                    log.write(stamp + " " + raw.decode("utf-8", "replace"))
                    log.flush()
    finally:
        connection.close()


if __name__ == "__main__":
    main()
