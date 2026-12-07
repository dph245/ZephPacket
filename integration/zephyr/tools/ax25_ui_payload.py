#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Print an AX.25 UI frame with FCS as native LoRa payload hex. Offline only."""
import argparse
import re

INFO = b"HELLO ZEPHPACKET"


def address(text, *, flag=False, last=False):
    match = re.fullmatch(r"([A-Z0-9]{1,6})(?:-([0-9]|1[0-5]))?", text.upper())
    if not match:
        raise argparse.ArgumentTypeError(f"Ungültige AX.25-Adresse: {text!r}")
    call, ssid = match.groups()
    return (bytes(ord(char) << 1 for char in call.ljust(6)) +
            bytes([0x60 | int(ssid or 0) << 1 | (0x80 if flag else 0) | int(last)]))


def fcs(data):
    crc = 0xFFFF
    for octet in data:
        crc ^= octet
        for _ in range(8):
            crc = (crc >> 1) ^ (0x8408 if crc & 1 else 0)
    return (crc ^ 0xFFFF).to_bytes(2, "little")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", default="ZPTEST", help="Quelle, optional mit SSID")
    parser.add_argument("--destination", default="ZPRX", help="Ziel, optional mit SSID")
    parser.add_argument("--via", action="append", default=[], help="Via, optional mit SSID")
    args = parser.parse_args()
    if len(args.via) > 6:
        parser.error("Das ZephPacket-Profil erlaubt höchstens sechs Via-Adressen")
    try:
        frame = address(args.destination, flag=True)
        frame += address(args.source, last=not args.via)
        frame += b"".join(address(via, last=index == len(args.via))
                          for index, via in enumerate(args.via, start=1))
    except argparse.ArgumentTypeError as error:
        parser.error(str(error))
    frame += b"\x03\xf0" + INFO
    print((frame + fcs(frame)).hex(" "))


if __name__ == "__main__":
    main()
