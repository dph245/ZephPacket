#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Read-only MeshCore Companion check and optional local USB log display."""
import argparse
import asyncio
import logging
from pathlib import Path
import struct

NUS = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"


async def show_usb_log(path):
    while True:
        try:
            with path.open(encoding="utf-8", errors="replace") as log:
                # Read earlier boot messages too. The file is local to this run.
                while True:
                    offset = log.tell()
                    line = log.readline()
                    if line and line.endswith("\n"):
                        logging.info("USB | %s", line.rstrip())
                    else:
                        if line:
                            log.seek(offset)
                        await asyncio.sleep(0.25)
        except FileNotFoundError:
            await asyncio.sleep(1)
        except OSError as error:
            logging.warning("USB-Mitschnitt nicht lesbar (%s)", error)
            return


async def probe(client, disconnected):
    for service in client.services:
        logging.info("GATT %s %s", service.uuid, service.description)
        for characteristic in service.characteristics:
            logging.info("  %s %s", characteristic.uuid, ", ".join(characteristic.properties))

    service = client.services.get_service(NUS)
    if service is None:
        raise RuntimeError("MeshCore NUS fehlt")
    rx = service.get_characteristic(NUS_RX)
    tx = service.get_characteristic(NUS_TX)
    if rx is None or tx is None or "write" not in rx.properties or "notify" not in tx.properties:
        raise RuntimeError("MeshCore NUS hat nicht die erwarteten Eigenschaften")

    pending = None
    expected = b""
    expected_length = 0

    def notify(_characteristic, data):
        if pending is not None and not pending.done():
            if len(data) == expected_length and data.startswith(expected):
                pending.set_result(bytes(data))

    async def request(command, prefix, length):
        nonlocal pending, expected, expected_length
        expected, expected_length = prefix, length
        pending = asyncio.get_running_loop().create_future()
        link_lost = asyncio.create_task(disconnected.wait())
        try:
            await asyncio.wait_for(client.write_gatt_char(rx, command, response=True), 5)
            await asyncio.wait({pending, link_lost}, timeout=5,
                               return_when=asyncio.FIRST_COMPLETED)
            if pending.done():
                return pending.result()
            if disconnected.is_set():
                raise RuntimeError("Verbindung während der Companion-Abfrage verloren")
            return None
        finally:
            link_lost.cancel()
            await asyncio.gather(link_lost, return_exceptions=True)
            pending.cancel()
            pending = None

    await asyncio.wait_for(client.start_notify(tx, notify), 15)
    core = await request(b"\x38\x00", b"\x18\x00", 11)
    if core is None:
        raise RuntimeError("Keine Companion-Antwort auf GET_STATS (Core)")
    battery, uptime, errors, queue = struct.unpack_from("<HIHB", core, 2)
    logging.info("Companion erreichbar | Akku=%d mV Uptime=%d s Fehler=0x%04x Queue=%d",
                 battery, uptime, errors, queue)

    info = await request(b"\x16\x0e", b"\x0d", 82)
    if info is not None:
        model = info[20:60].split(b"\x00", 1)[0].decode("ascii", "replace")
        firmware = info[60:80].split(b"\x00", 1)[0].decode("ascii", "replace")
        logging.info("Board=%r Firmware=%r Kontakte=%d", model, firmware, 2 * info[2])
        if info[2] != 60:
            logging.warning("Abnahmekriterium 120 Kontakte verfehlt")
    else:
        logging.warning("DEVICE_QUERY fehlt. Die Antwort braucht eine ATT-MTU von mindestens 85.")

    radio = await request(b"\x38\x01", b"\x18\x01", 14)
    if radio is not None:
        noise, rssi, snr_x4, tx_seconds, rx_seconds = struct.unpack_from("<hbbII", radio, 2)
        logging.info("MeshCore-Radio | Noise=%d dBm RSSI=%d dBm SNR=%.2f dB TX=%d s RX=%d s",
                     noise, rssi, snr_x4 / 4, tx_seconds, rx_seconds)
    else:
        logging.warning("Keine Companion-Antwort auf GET_STATS (Radio)")


async def monitor(args):
    from bleak import BleakClient, BleakScanner
    from bleak.exc import BleakError

    usb_reader = asyncio.create_task(show_usb_log(args.usb_log)) if args.usb_log else None
    connected_before = False
    try:
        while True:
            try:
                logging.info("Suche Heltec")
                if args.address:
                    device = await BleakScanner.find_device_by_address(args.address, timeout=8)
                else:
                    discovered = await BleakScanner.discover(timeout=8, return_adv=True)
                    matches = [device for device, ad in discovered.values()
                               if ad.local_name == args.name and NUS in ad.service_uuids]
                    if len(matches) > 1:
                        raise SystemExit("BLE-Name mehrdeutig. Bitte --address verwenden: " +
                                         ", ".join(device.address for device in matches))
                    device = matches[0] if matches else None
                if device is None:
                    raise RuntimeError("Heltec nicht gefunden")
                disconnected = asyncio.Event()
                async with BleakClient(device, pair=args.pair, timeout=60,
                                       disconnected_callback=lambda _: disconnected.set()) as client:
                    logging.info("%s verbunden mit %s",
                                 "Erneut" if connected_before else "Erstmals", device.address)
                    connected_before = True
                    await probe(client, disconnected)
                    await disconnected.wait()
                    logging.warning("BLE-Verbindung getrennt")
            except (BleakError, OSError, RuntimeError, TimeoutError) as error:
                logging.warning("BLE-Prüflauf unterbrochen (%s)", error)
            await asyncio.sleep(3)
    finally:
        if usb_reader:
            usb_reader.cancel()
            await asyncio.gather(usb_reader, return_exceptions=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--name", help="Exakter BLE-Anzeigename")
    target.add_argument("--address", help="Bluetooth-Adresse des Heltec")
    parser.add_argument("--pair", action="store_true", help="Kopplung über BlueZ anfordern")
    parser.add_argument("--usb-log", type=Path, help="Lokales Mitschnittfile live anzeigen")
    args = parser.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    try:
        asyncio.run(monitor(args))
    except ModuleNotFoundError as error:
        if error.name != "bleak":
            raise
        parser.error("Bleak fehlt. Installation: python -m pip install bleak==3.1.0")
    except KeyboardInterrupt:
        logging.info("Prüfclient beendet")


if __name__ == "__main__":
    main()
