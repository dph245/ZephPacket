# Dual-RX-Abnahme mit drei Heltec V3

Am 8. Dezember 2026 bestätigte Heltec 2 alle elf Sendeaufträge zwischen 09:01:34 und 09:02:23 MEZ. Heltec 1 und 3 empfingen je fünf MeshCore- und fünf AX.25-Referenzframes genau einmal. Beide Empfänger bestätigten für `B01` eine gültige LoRa-Payload-CRC und eine ungültige AX.25-FCS. `B01` blieb auf beiden Ausgabepfaden ohne Zustellung.

## Geräte und Funkprofil

esptool 5.6.0 bestätigte die ESP32-S3-Basis-MACs über die USB-Pfade aus dem [Laborinventar](../../LAB.md). Vor jedem Schreibzugriff wurde der Abgleich wiederholt. Bei Heltec 1 wurde die App in Slot 0 ersetzt. Bei Heltec 3 wurde der Flash gelöscht und MCUboot mit derselben Dual-RX-App installiert. esptool verifizierte alle Schreibvorgänge. Bei Heltec 2 stimmte der gelesene Flash mit MCUboot und dem bestehenden UART-Referenzimage überein. Nach dem Lauf bestätigte `verify-flash` auf Heltec 3 beide Abbilder. Nach dem Neustart waren 869,525 MHz bei 62,5 kHz, SF8, CR 4/8 und das CAD-Intervall von 15 s weiterhin aktiv. Beide Empfänger bleiben auf dem Laborprofil.

| Image | SHA-256 |
| --- | --- |
| Dual-RX-App auf Heltec 1 und 3 | `e999c3a9a274733dfd7c068b899fb5013f55e3da00ba11b73a518ff996d99f7d` |
| UART-Referenz-App auf Heltec 2 | `a2a2aeb7c67c5d041617e8ce7ac795aac781731abb38512157661c5cc1bfa963` |
| MCUboot | `a17c9d2abf131552b5be8fdf8dc49521b4ca275face3dc777297c8c98e8122a7` |

Antennenlauf in Deutschland mit dem Profil der [vorherigen Referenzprobe](HELTEC_ACCEPTANCE.md#gezählte-empfangsprobe-mit-zwei-heltec-v3). 869,525 MHz bei 62,5 kHz, SF8, CR 4/8, privatem Syncword, 32 Präambelsymbolen, explizitem Header und LoRa-Payload-CRC. Heltec 2 verwendete −9 dBm konfigurierte Sendeleistung und UART-Einzelaufträge. Die Empfänger meldeten `probe.interval=15` und automatische CAD-Kalibrierung. Ihre bestehende physische LoRa-TX-Sperre blieb aktiv.

Die nominelle Airtime der elf LoRa-Payloads beträgt zusammen 4,353024 s bei 4,096 ms Symbolzeit. Berechnet je Frame aus Präambel, explizitem Header, Payload-Länge und PHY-CRC bei deaktivierter LDRO. Der kürzeste protokollierte Abstand zwischen `DONE` und dem nächsten UART-Auftrag lag bei 4,407 s. Die Alternative mit höchstens 10 % Arbeitszyklus für 869,4–869,65 MHz wurde zugrunde gelegt. Sendeleistung und Airtime sind Konfigurationswert und Rechnung. Die Abschlussmeldungen stammen vom Sendetreiber. [Bundesnetzagentur Vfg. 91/2025, Tabellen 2 und 3](https://www.bundesnetzagentur.de/DE/Fachthemen/Telekommunikation/Frequenzen/Allgemeinzuteilungen/_DL/vfg91_2025.pdf?__blob=publicationFile&v=3#page=17)

## Auswertung

Die MeshCore-Bytes wurden in den BLE-Rohpaketmeldungen vollständig verglichen. Für AX.25 wurden Quelle `ZPTEST-0`, Ziel `ZPRX-0`, UI, PID `f0`, der Pfad `TRACE-15` bei `A02` und `A04`, die exakten Informationsbytes `ZPREF07 A01` bis `ZPREF07 A05` und die CRC-32 des gesamten Payloads geprüft. Die UART-Diagnose übernimmt den tatsächlichen FCS-Befund der bestehenden Klassifikation. CRC-32 und Payload-Länge dienen der Zuordnung zur synthetischen Testfolge.

| Synthetischer Frame | LoRa-Payload in Bytes | CRC-32 | Heltec 1 | Heltec 3 |
| --- | ---: | --- | ---: | ---: |
| M01 | 13 | `8a7fa590` | 1 | 1 |
| A01 | 29 | `3d6fa4a7` | 1 | 1 |
| M02 | 13 | `1376f42a` | 1 | 1 |
| A02 | 36 | `89e1fa02` | 1 | 1 |
| M03 | 13 | `6471c4bc` | 1 | 1 |
| A03 | 29 | `e4787168` | 1 | 1 |
| M04 | 13 | `fa15511f` | 1 | 1 |
| A04 | 36 | `39a88212` | 1 | 1 |
| M05 | 13 | `8d126189` | 1 | 1 |
| A05 | 29 | `54310978` | 1 | 1 |
| B01 | 29 | `52f0be7c` | 0 Zustellungen, 1 FCS-Abweisung | 0 Zustellungen, 1 FCS-Abweisung |

Je Empfänger stieg der MeshCore-Direct-RX-Zähler von 0 auf 5. RX-Fehler, MeshCore-TX und TX-Airtime blieben null. Für beide Empfänger sind je drei `CAD_CLEAR` mit bestätigtem Standby während der Referenzfolge protokolliert. Je ein gleichartiger Abschluss wurde unmittelbar davor und im nachlaufenden Beobachtungsfenster verzeichnet. `CAD_BUSY` und gezielte Überlappungen von CAD und Paketbeginn waren in diesem Lauf nicht Gegenstand der Abnahme.

## Reproduktion und Nachweise

- Ausgangspunkt ZephPacket `994e7b06b52bf5f8f8eb8bab0808c4fbb6578b6b` mit dem Diagnose-Delta dieses Commits. ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a`, MCUboot `4ad66c8fcea2bb80156274d25df0d239e2142d02` und die übrigen West-Pins der 0A-Baseline.
- Linux x86_64, GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1. Die [Release- und ASan/UBSan-Befehle](../TEST_STRATEGY.md#heltec-ble-abnahmekandidat) liefen mit je 7/7 CTest-Fällen. LeakSanitizer war deaktiviert. `integration/zephyr/test-rx-baseline.sh /home/oliver/src/zinkcore` bestand mit 270/270 Fällen. Die übrigen Boardbuilds und Geräteprofile wurden in diesem Sprint nicht wiederholt.
- `integration/zephyr/build-candidates.sh "$lab_west" heltec-acceptance` baute die App mit MCUboot im isolierten West-Baum. `SOURCE_DATE_EPOCH=1796601600 TZ=UTC`, Zephyr SDK 1.0.1. Im App-ELF verzweigt `lora_radio_zc_send_async` weiterhin zu `zp_hw_refuse_tx`.
- Lokale Nachweise unter `.zp-ref-bench/dual/`. `trial.py` steuert die beiden BLE- und UART-Beobachter und den externen, fest begrenzten Referenzsender. `run-1/result.json`, `run-1/sender.log` und `run-1/h{1,3}-references.log` enthalten die abgeglichenen Frames und Befunde. Die Sendervektoren stehen in `.zp-ref-bench/ref_sender/frames.json`. Die vollständigen UART-Mitschnitte und die BLE-Kopplungsdaten bleiben lokal.
