# Laborinventar

Am 8. Dezember 2026 wurden alle drei Heltec WiFi LoRa 32 V3 über USB ausgelesen. Als Gerätekennung dient die ab Werk im eFuse hinterlegte Basis-MAC des ESP32-S3. Alle drei Chips meldeten Revision v0.2.

| Laborkennung | Zuletzt dokumentierte Rolle | ESP32-S3-Basis-MAC | USB-Pfad unter `/dev/serial/by-path/` | UART beim Auslesen |
| --- | --- | --- | --- | --- |
| Heltec 1 | ZephPacket AX.25-TX-Laborkandidat mit RX/CAD | `ac:a7:04:00:d3:b4` | `pci-0000:00:14.0-usb-0:8:1.0-port0` | `/dev/ttyUSB1` |
| Heltec 2 | ZephPacket Dual-RX-Observer | `3c:0f:02:ee:6c:48` | `pci-0000:00:14.0-usb-0:4:1.0-port0` | `/dev/ttyUSB0` |
| Heltec 3 | ZephPacket Dual-RX-Observer | `e8:3d:c1:e3:4c:a0` | `pci-0000:00:14.0-usb-0:5:1.0-port0` | `/dev/ttyUSB2` |

Alle drei CP2102-USB-Brücken melden die Seriennummer `0001`. Seit dem [Referenztest vom 7. Dezember](docs/phase2-zephyr/HELTEC_ACCEPTANCE.md#gezählte-empfangsprobe-mit-zwei-heltec-v3) haben Heltec 1 und 2 ihre `ttyUSB`-Nummern getauscht. Für schreibende Zugriffe den physischen USB-Pfad wählen und die Basis-MAC abgleichen.

Ausgelesen mit esptool 5.6.0 über den ROM-Bootloader. `PORT` steht für den vollständigen physischen USB-Pfad aus der Tabelle.

```bash
python -m esptool --chip esp32s3 --port "$PORT" --no-stub --after hard-reset read-mac
```

Jedes Board wurde für die lesende Abfrage kurz neu gestartet. Firmwarestände und Testparameter stehen im [Drei-Heltec-Lauf](docs/phase2-zephyr/HELTEC_DUAL_RX.md) und im [Sprint-2-Gerätebefund](docs/phase2-zephyr/HELTEC_NATIVE_TX.md#gerätebefund).
