# Sprint 2 – Nativer AX.25-TX auf Heltec V3

Stand 8. Dezember 2026. **Heltec 1 läuft mit dem einmaligen TX-Laborprofil. Heltec 2 und 3 sind als Observer eingerichtet.** Das Sprintprofil ist 869,525 MHz bei 62,5 kHz, SF8, CR 4/8 und `probe.interval=15`. Die synchronisierte Qualifikation bleibt eigenständig. [ADR 0010](../adr/0010-heltec-funktionaler-tx-labortest.md)

## Funktionaler Gerätekandidat

`integration/zephyr/build-candidates.sh "$lab_west" heltec-tx-lab` baut im separaten, aus den 0A-Pins erzeugten West-Baum. Verwendet wurden Linux x86_64, Zephyr SDK 1.0.1, West 1.5.0, `SOURCE_DATE_EPOCH=1796601600 TZ=UTC` und der zuvor dokumentierte ZInkCore- und Zephyr-Pin. Das BLE-Profil behält 120 Kontakte und durchgehenden Empfang. Die signierte App mit SHA-256 `03abf9b622c7c06f620bd344bb5a0f52a16fecfaef4d0235544d83385c34a3bd` wurde in Slot 0 von Heltec 1 geschrieben. esptool verifizierte den Schreibvorgang nach ROM-MAC-Abgleich am physischen Anschluss. MCUboot bleibt bei Offset `0x0`.

Die physische Companion-UART-Textkonsole nimmt `ZP-AX25-STATUS` und den Einzelbefehl `ZP-AX25-ONCE` an. Der Einzelbefehl in der Neustartsperre wurde auf dem Gerät mit `REFUSED` beantwortet und verbrauchte das Einzelkontingent nicht. Die UART-Meldungen in `.zp-ref-bench/tx-lab/probe.log` enthalten `guard_end=3605175100` und danach `attempted=0`. Alle drei Geräte meldeten das aktive Laborprofil über BLE und eine CAD-Probe mit bestätigtem Standby. Der Host hält UART und BLE durchgehend offen, weil das erneute Öffnen des CP2102 im Messaufbau einen Neustart auslösen kann. Der Sender darf erst nach dem live bestätigten Ablauf des Beobachtungsfensters angefordert werden.

Release und ASan/UBSan bestanden mit je 7/7 CTest-Fällen. Der neue Fall in `test_radio` prüft Bestätigung ohne T1, volle Buchung und Ablehnung von Chip-Completion bei fehlendem Opt-in oder vorhandener Startfrist. `native_sim` bestand mit 22/22 bei 10.000 Ticks/s. `integration/zephyr/test-rx-baseline.sh /home/oliver/src/zinkcore` bestand mit 270/270. Der separat erneut gebaute passive `heltec-acceptance`-Kandidat enthält keine Labor-TX-Symbole. Sein `lora_radio_zc_send_async` ruft weiterhin `zp_hw_refuse_tx` auf. Andere Boards und ein Betrieb außerhalb des Laborprofils wurden in dieser Fortsetzung nicht geprüft.

## Erster Sendeversuch am 8. Dezember 2026

Die unveränderte UART-/BLE-Sitzung bestätigte um 10:32:33 MEZ `now_us=3606293200` nach der Grenze `guard_end=3605174100`. Der Einzelbefehl wurde anschließend einmal ausgeführt. Heltec 1 meldete für Manager-Auftrag 1 `CAD_CLEAR`, Übergabe mit Token 1, SX1262-IRQ `0x0001` (`TX_DONE`) und `rx_resumed=1`. Der Manager endete mit `SENT/COMPLETED`, reservierte und buchte je 600.000 µs und gab `measured_us=0 end_us=0` aus. Die Logzeit des IRQs war `3618938300` µs in der Gerätezeitbasis. [Zeitgrenzen und Chipbefund](../adr/0010-heltec-funktionaler-tx-labortest.md)

Die Mitschnittsoftware übernahm aus dem früheren reinen RX-Lauf die Regel, bei einem TX-Eintrag abzubrechen. Sie löste am erwarteten Eintrag von Heltec 1 aus, bevor die Observer-Ausgaben gesichert waren. Der nachträgliche UART-Pufferabruf lieferte keinen passenden AX.25-Datensatz. Für diesen Versuch sind deshalb der Chip- und Managerabschluss sowie der gemeldete RX-Rearm belegt. Zustellung auf beiden Observern und anschließender MeshCore-Empfang werden separat nachgeprüft. Die privaten Rohlogs liegen in `.zp-ref-bench/tx-lab/live-session/`.

Die Mitschnittsoftware erlaubt den erwarteten TX-Eintrag jetzt ausschließlich auf Heltec 1 und liest die beiden Observer zuerst aus. Der Laboradapter aktualisiert vor der Auftragseinreihung auch den Manager-Zeitstempel. Dadurch verwendet `QUEUED` die aktuelle Uptime aus diesem Lauf. Der korrigierte, erneut nach ROM-MAC-Abgleich geschriebene und verifizierte App-Hash ist `32ae58be94a33405fe6b36861d8f5d3c3bd1380f28f226cd7dabcc3233542b92`.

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

## Ausgangsstand vor der Fortsetzung

Die frühere Companion-Firmware auf Heltec 1 verwendete den passiven [Manager-Adapter](../../integration/zephyr/offline_radio.c). Er liefert keine qualifizierte Funkruhe, beginnt kein Manager-CAD und gibt `START_NO_RF` zurück. Die regulären Gerätekandidaten verwenden diesen Adapter weiterhin. Der bestandene Simulatorfall nutzt einen synthetischen SPI/DIO-Endpunkt.

Für die Gerätequalifikation fehlt der synchronisierte Nachweis von physischer Startlatenz, Funkruhe und physischem TX-Ende. Der [Hardwareplan](HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only) verlangt dafür eine Zeitbasis für SPI-CS, BUSY, DIO1, RF-Hüllkurve und Tokenmarker sowie den Stopp- und Timeout-Nachweis unter Last. Der verfügbare SDR-Stream ergänzt den HF-Teil dieses Aufbaus.

In der ersten Sprint-Etappe sendete Heltec 1 keinen Testframe. Die Ergebnisse dieser Etappe oben betreffen die Observer und den Simulator.
