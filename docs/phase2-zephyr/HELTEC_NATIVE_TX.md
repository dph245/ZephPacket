# Sprint 2 – Nativer AX.25-TX auf Heltec V3

Stand 8. Dezember 2026. **Die Observer sind eingerichtet. Die Freigabe und Abnahme von nativem TX auf Heltec 1 stehen aus.** Der direkte Sendepfad des Gerätekandidaten ist weiterhin geschlossen. Das Sprintprofil ist 869,525 MHz bei 62,5 kHz, SF8, CR 4/8 und `probe.interval=15`.

## Gerätebefund

- Heltec 2 wechselte vom externen Referenzsender zum Dual-RX-Observer. Vor dem Flashen bestätigte esptool 5.6.0 die Basis-MAC `3c:0f:02:ee:6c:48` aus dem [Laborinventar](../../LAB.md) und verifizierte den MCUboot-Digest. Der Schreibvorgang in Slot 0 verifizierte die signierte Dual-RX-App `e999c3a9a274733dfd7c068b899fb5013f55e3da00ba11b73a518ff996d99f7d` aus der [Dual-RX-Abnahme](HELTEC_DUAL_RX.md#geräte-und-funkprofil).
- Heltec 2 und 3 meldeten per BLE das Sprintprofil und das CAD-Intervall. Um 09:12:06 MEZ zeigte jeder UART für Token 1 `CAD_CLEAR` und anschließend `STANDBY`. Die BLE-Statistik meldete bei beiden RX-Fehler, LoRa-TX und TX-Airtime null. Die Schrittprotokolle liegen lokal unter `.zp-ref-bench/dual/sprint2-observers/` und im zugehörigen `.log`.
- Der SDRplay RSP1a empfing bei 869,525 MHz mit 2 MS/s und 200 kHz Bandbreite über SoapySDR 0.8.1. In zwei Sekunden lieferte die API 3.963.968 IQ-Samples ohne leere oder fehlerhafte Leseblöcke. Sie meldete `hasHardwareTime=0` und lieferte keine getakteten Leseblöcke. Der Test speicherte nur Streamstatistik unter `.zp-ref-bench/dual/sprint2-rsp1a.log`. Der SDR-Empfang ist verfügbar, die gemeinsame Zeitreferenz zu NSS, BUSY, DIO1 und PA/RF von Heltec 1 fehlt.

## Reproduzierter Softwarebefund

Im Ausgangscommit `78ea7d3` brach der `native_sim`-Build an vier Aufrufen von `zp_offline_mesh_rx` ab. Beim Wechsel der Abnahmediagnose zur Funktion mit RX-Metadaten war der zusätzliche Parameter im älteren Simulatorharness nicht nachgetragen worden. Der Replay übergibt jetzt explizit `NULL`, da dieses Harness keine Geräteradio-Metadaten hat.

Der neue `native_sim`-Fall `chip_adapter::test_sx1262_ax25_ui_and_shared_airtime` kodiert `HELLO ZEPHPACKET` als AX.25-UI mit PID `f0`. Er vergleicht alle 34 Bytes einschließlich FCS mit der unabhängigen Ausgabe von `python3 integration/zephyr/tools/ax25_ui_payload.py`. Der modellierte SX1262 übergibt die exakten Bytes erst nach `CAD_CLEAR`. Für dieselbe Auftrags-ID liefert der Manager genau einen Abschluss `SENT/COMPLETED` mit dem modellierten TX-Ende sowie 476.160 µs Reservierung und Buchung. Die Buchung hält einen nachfolgenden MeshCore-TX-Auftrag im selben simulierten Airtime-Fenster zurück. Der anschließende MeshCore-RX-Vektor bleibt bei der Dispatcher-Übergabe bytegleich. Die Budgetgrenzen dieses Tests sind zur Prüfung der gemeinsamen Admission verkürzt.

Die 476.160 µs sind die nominelle LoRa-Airtime für 34 Byte Payload bei 32 Präambelsymbolen, explizitem Header, LoRa-CRC und deaktivierter LDRO. Für das tatsächliche Laborprofil führt die Bundesnetzagentur 869,4–869,65 MHz mit maximal 500 mW ERP und alternativ bis zu 10 % Arbeitszyklus. Diese Werte betreffen den späteren Feldlauf. [Bundesnetzagentur Vfg. 91/2025, Tabellen 2 und 3](https://www.bundesnetzagentur.de/DE/Fachthemen/Telekommunikation/Frequenzen/Allgemeinzuteilungen/_DL/vfg91_2025.pdf?__blob=publicationFile&v=3#page=17)

## Prüfbefehle und Umfang

Linux x86_64 mit GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1, ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Die [Release- und ASan/UBSan-CTest-Befehle](../TEST_STRATEGY.md#heltec-ble-abnahmekandidat) bestanden jeweils mit 7/7. `integration/zephyr/test-rx-baseline.sh /home/oliver/src/zinkcore` bestand mit 270/270. LeakSanitizer war deaktiviert.

Im vorbereiteten West-Baum mit `ZEPHYR_TOOLCHAIN_VARIANT=host` wurden je 22/22 Fälle bei 10.000 Ticks/s regulär und mit ASan/UBSan geprüft. Der Zusatzlauf bei 32.768 Ticks/s wählte den neuen AX.25-Fall aus und bestand mit 1/1 bei 21 bewusst abgewählten Fällen.

```bash
west build -b native_sim/native/64 -d "$out" "$repo/integration/zephyr/tests" -- \
  -DZP_DUAL_PASSIVE=ON -DZP_DIAG_RING=ON
timeout 45 "$out/zephyr/zephyr.exe"

west build -b native_sim/native/64 -d "$out_san" "$repo/integration/zephyr/tests" -- \
  -DZP_DUAL_PASSIVE=ON -DZP_DIAG_RING=ON -DCONFIG_ASAN=y -DCONFIG_UBSAN=y
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  timeout 45 "$out_san/zephyr/zephyr.exe"

west build -b native_sim/native/64 -d "$out_32768" "$repo/integration/zephyr/tests" -- \
  -DZP_DUAL_PASSIVE=ON -DZP_DIAG_RING=ON -DCONFIG_SYS_CLOCK_TICKS_PER_SEC=32768
timeout 45 "$out_32768/zephyr/zephyr.exe" \
  '-test=chip_adapter::test_sx1262_ax25_ui_and_shared_airtime'
```

Die Observer verwenden den vorhandenen Gerätebuild. Ein TX-Gerätebuild, andere Boardvarianten und die weiteren Simulatorprofile waren nicht Gegenstand dieses Laufs.

## Offene Gerätefreigabe

Die Companion-Firmware auf Heltec 1 verwendet den passiven [Manager-Adapter](../../integration/zephyr/offline_radio.c). Er liefert keine qualifizierte Funkruhe, beginnt kein Manager-CAD und gibt `START_NO_RF` zurück, ohne einen Chipbefehl anzustoßen. Zusätzlich weist der native Treiber physische Sendepfade ab. Der bestandene Simulatorfall nutzt einen synthetischen SPI/DIO-Endpunkt.

Für die Freigabe fehlen der gerätegebundene TX-Adapter und der synchronisierte Nachweis von physischer Startlatenz, Funkruhe und tokengebundenem Abschluss. Der [Hardwareplan](HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only) verlangt dafür eine Zeitbasis für SPI-CS, BUSY, DIO1, RF-Hüllkurve und Tokenmarker sowie den Stopp- und Timeout-Nachweis unter Last. Der verfügbare SDR-Stream ergänzt den HF-Teil dieses Aufbaus. Das bestehende Manager-Fenster ab bestätigter Funkruhe bleibt Voraussetzung bei unbekannter Airtime-Historie.

Heltec 1 hat in diesem Sprint keinen Testframe gesendet. Der Empfang dieses Frames auf beiden Observern, physisches TX-Ende, Geräte-Airtime-Buchung und MeshCore-Empfang nach physischem TX bleiben offen.
