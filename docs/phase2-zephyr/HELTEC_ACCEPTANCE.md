# Erste Geräteabnahme mit Heltec V3 BLE

Der Review-Kandidat ist für ein Heltec WiFi LoRa 32 V3 mit ESP32-S3 und SX1262 gebaut. Das Profil heißt `heltec-acceptance`. Es empfängt MeshCore und AX.25 auf demselben LoRa-Profil, verwendet den bestehenden MeshCore-Companion über BLE und gibt AX.25-Diagnose auf UART0 aus. LoRa-TX bleibt gesperrt. Duty-Cycle-RX ist deaktiviert. Die Geräteabnahme erfolgt gemeinsam mit dem Product Owner. Der Entwicklungsbranch steht vor einer Übernahme auf `main` zur unabhängigen Review.

## Vorbereitung und USB

1. Boardrevision, HF-Variante und vorherige Firmware notieren. Vor einem Flash die bisherige Firmware sowie Identität, Kontakte und Einstellungen über den vorhandenen Wartungsweg sichern. Bei abweichendem oder unbekanntem Flash-Layout zuerst die Sicherungs- und Rückkehrmöglichkeit klären. Der Kandidat erwartet das ZInkCore-MCUboot-Layout für dieses Board. Ein noch ausstehendes Update in Slot 1 vorab klären.
2. Im Paketverzeichnis `sha256sum -c SHA256SUMS` ausführen. Die App heißt `heltec-v3-ble-dual-rx-cad.signed.bin`, der passende Bootloader `heltec-v3-mcuboot.bin`. Das `.signed.bin`-Format enthält den MCUboot-Imageheader. Der gepinnte Lab-Bootloader prüft das Image ohne kryptografische Signatur.
3. Im gemeinsamen Termin den vorgesehenen USB-Port bestimmen, zum Beispiel über `ls -l /dev/serial/by-id/`. Aus dem reproduzierten West-Build verwendet `west flash -d "$candidate/zp-heltec-dual-acceptance" --esp-device "$PORT"` den Sysbuild-Runner in der Reihenfolge MCUboot, App. Mit den gelieferten Binärdateien sind die vom Runner aufgelösten Offsets `0x0` für MCUboot und `0x10000` für die App. Falls esptool direkt verwendet wird, gilt für diesen Build `esptool --chip esp32s3 --port "$PORT" write-flash --flash-mode dio --flash-size 8MB --flash-freq 80m 0x0 heltec-v3-mcuboot.bin 0x10000 heltec-v3-ble-dual-rx-cad.signed.bin`. Kein Gesamtlöschen verwenden. Settings beginnen bei `0x79c000`, LittleFS bei `0x7a0000`.
4. UART0 am USB-UART-Adapter des Boards öffnen, 115200 Baud, 8N1, ohne Flow Control. Aus einer Python-Umgebung mit pyserial kann der Mitschnitt so gestartet werden:

   ```bash
   python -m serial.tools.miniterm --raw --dtr 0 --rts 0 "$PORT" 115200 | tee heltec-usb.log
   ```

5. Neustart im Mitschnitt festhalten. Erwartet wird `ZephPacket Heltec BLE dual RX/CAD-only: LoRa TX and duty-cycle RX disabled`. Fehlt die Meldung, den UART, den Image-Hash und den MCUboot-Start prüfen, bevor Ergebnisse gewertet werden. Logs enthalten AX.25-Rufzeichen und Nutzdaten. Im Abnahmeprotokoll nur freigegebene Prüfaufnahmen weitergeben.

## Companion über BLE

BlueZ und Bluetooth am Linux-PC aktivieren. Vor dem Prüflauf andere MeshCore-Apps vom Heltec trennen. Bei einer Erstkopplung den Pairing-Agent des Desktops oder einen BlueZ-Agent mit Passkey-Eingabe bereithalten. Den lokal eingestellten Passkey verwenden.

```bash
python3.13 -m venv .venv-heltec
source .venv-heltec/bin/activate
python -m pip install bleak==3.1.0 pyserial
python integration/zephyr/tools/heltec_ble_probe.py \
  --name '<genauer BLE-Anzeigename>' --pair --usb-log heltec-usb.log
```

`--address` wählt das Gerät bei mehrdeutigem Namen über die Adresse. Bei bestehender Bindung kann `--pair` entfallen. Der Client listet GATT-Dienste und Eigenschaften auf. Er prüft die Companion-Erreichbarkeit mit `GET_STATS` und liest mit `DEVICE_QUERY` Modell, Firmware und das Kontaktlimit. Erwartet sind **120 Kontakte**. Eine fehlende Geräteinfo bei erfolgreichem Core-Stats-Reply separat protokollieren. Die Geräteinfo benötigt eine ATT-MTU von mindestens 85 Bytes. Die Radio-Stats sind die vorhandenen MeshCore-Werte. AX.25-Ausgaben kommen über USB und werden bei `--usb-log` im selben Terminal angezeigt. Die USB-Datei bei einem neuen Lauf frisch anlegen und während desselben Laufs fortschreiben. Der Client protokolliert Abbruch und Wiederverbindung und wiederholt danach die GATT- und Companion-Abfragen. Für den Reconnect-Test das Testgerät einmal neu starten. Anschließend den Prüfclient beenden und die bestehende MeshCore-App am gleichen BLE-Profil testen.

## Abnahmeschritte im Messaufbau

| Schritt | Bestanden, wenn |
| --- | --- |
| LoRa-TX-Sperre | Bei beaufsichtigten lokalen Companion-Sende- und Administrationsversuchen einschließlich `cad.ceiling` zeigt der Geräte-Log eine Ablehnung und der RF-/SPI-Trace enthält keinen Sende- oder Testträger-Start. Bei einem tatsächlich beobachteten TX-Trigger oder einer unerwarteten RF-Aussendung die Abnahme abbrechen. |
| MeshCore-Empfang | Die Companion-App erhält die vereinbarten gültigen Referenzpakete vor und nach dem AX.25-Frame. Für den Bytevergleich und CONTROL/RAW die Dispatcher-Evidenz aus dem [Hardwareplan](HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only) erfassen. Jedes gültige MeshCore-Paket wird einmal zugestellt. |
| AX.25-Empfang | Der separat bediente Referenzsender liefert genau den freigegebenen UI-Frame. USB zeigt `AX25`, beide Rufzeichen, Via, Typ `UI`, PID `f0`, `phy_crc=ok fcs=ok`, `info_len=16`, RSSI in dBm, SNR in Viertel-dB und den Zeitpunkt des RX-Callbacks als Uptime in Millisekunden. Der Hexdump zeigt `HELLO ZEPHPACKET`. Ein Prüf-Frame mit korrekt empfangener PHY-CRC und absichtlich falscher AX.25-FCS liefert keine AX.25-Ausgabe. |
| CAD-only | `get probe.interval` und `get cad.stats` über die vorhandene lokale Companion-CLI prüfen. Den bestehenden Kalibrierpfad mit freigegebenem Prüfaufbau im ruhigen Kanal und mit synchronisiertem Prüf-LoRa-Signal beobachten. Erwartet sind passendes CAD-Token, CAD_CLEAR beziehungsweise CAD_BUSY und das anschließende RX beziehungsweise begrenzte Folge-RX. `probe.interval=0` deaktiviert die Kalibrierung. Die bestehende Einstellung nur für den vereinbarten Test ändern und danach wiederherstellen. |
| RX-Recovery | Im instrumentierten Prüfaufbau zuerst einen Fehler mit gesperrtem RX/CAD beobachten. Mit unverändertem PHY darf der Treiber neuen RX erst nach erfolgreicher Wiederherstellung und Konfiguration starten. DIO, BUSY und SPI über Fehler, Recovery und Rearm erfassen. Nach dem Wiederanlauf erneut einen gültigen MeshCore- und AX.25-Frame beobachten. |
| Last und Verluste | Den Log über Reconnects und eine kontrollierte Paketfolge mit belegter Kontaktliste mitschneiden. Logs zu `RADIO ring_lost`, Zephyr-Log-Drops oder unvollständige Hexdumps als Diagnoselücken protokollieren. Die Messungen zu Speicher und Zeiten stehen im [Hardwareplan](HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only). |

Die Zeitstempel im AX.25-Datensatz und in `RADIO` beziehen sich auf den jeweiligen Gerätestart. Die Zeit des Linux-Logs dient zur Zuordnung zum externen Messaufbau. In der numerischen Radioausgabe bedeutet `op=1` CAD, `op=2` TX, `op=3` RX und `op=4` Konfiguration. `kind=3/4/5/6` steht für CAD_CLEAR/BUSY/ERROR/TIMEOUT, `kind=19` für Recovery und `kind=21` für eine abgewiesene Sendung. Ein vollständiges Mapping steht in [radio_diagnostic.h](../../include/zephpacket/radio_diagnostic.h). Ein Software-Standby und ein TX-Zähler von null ersetzen die Messung der tatsächlichen Funkruhe nicht.

Im Ergebnisprotokoll je Schritt Gerät, Hashes, Profil, Funkparameter, Gegenstelle, Messmittel, Erwartung, Beobachtung und bestanden/offen/verfehlt festhalten. Reproduzierbare Probleme mit Uhrzeit und zugehörigem SPI-/UART-Ausschnitt melden.

## Separater AX.25-Referenzsender

**Empfohlen ist der ThinkNode M1** in der passenden HF-Variante. Sein SX1262 entspricht der Funkchipfamilie des Heltec. Ein separat gebautes, in der Logik möglichst kleines Laborprogramm soll am bereits vorhandenen M1-Boardprofil die native Zephyr-LoRa-Schnittstelle nutzen und genau ein manuell freigegebenes Bytearray übertragen. Vor dem späteren Einsatz PHY-Konfiguration und Anzeige der tatsächlich gewählten Parameter prüfen. Ein stock MeshCore-RAW-Paket führt weiterhin einen MeshCore-Header und erfüllt den AX.25-Wirevertrag nicht. Der T1000-E mit LR1110 ist eine zweite Gegenstelle für die Chipfamilien-Interoperabilität. Dafür unter anderem das private Syncword gemäß LR1110-Abbildung wählen und die Modemparameter an der Quelle bestätigen. [Elecrow-M1-Handbuch](https://www.elecrow.com/download/product/CIL12901M/ThinkNode-M1_User_Manual.pdf) · [Seeed-T1000-E-Datenblatt](https://files.seeedstudio.com/wiki/SenseCAP/SenseCAP_T1000-E_General_Datasheet.pdf)

Das Offline-Werkzeug erstellt ausschließlich die Bytes. Die Standardadressen sind synthetische Laborbezeichner. Für einen separat zulässigen Test können Quelle, Ziel und Via mit `--source`, `--destination` und `--via` gesetzt werden.

```bash
python integration/zephyr/tools/ax25_ui_payload.py
# 34 Bytes, letzte zwei Bytes b6 07
```

| Parameter | Abgleich mit dem Heltec |
| --- | --- |
| Frequenz, Bandbreite, SF, CR | Aktive Frequenz in Hz, Bandbreite, SF und CR-Nenner aus der Companion-Konfiguration übernehmen. Bei lokal gespeichertem, noch nicht aktivem Preset nach dem Neustart erneut ablesen. |
| Präambel | 32 Symbole bis einschließlich SF8, 16 ab SF9. Diese Werte liefert die gepinnte Funktion `preambleLengthForSF`. |
| Syncword | Privat. SX1262-Registerwert `0x1424`. Bei APIs mit einem Byte die chipsetabhängige Übersetzung prüfen. |
| Sonstige PHY-Felder | LoRa, expliziter Header, normale IQ-Polarität, LoRa-Payload-CRC an. LDRO anhand der Symbolzeit passend zum Heltec setzen. Im gepinnten Treiber gilt die Schwelle über 16,38 ms, sofern das Board LDRO nicht erzwingt. |
| LoRa-Payload | AX.25-Ziel, Quelle und optional Via, UI-Control `03`, PID `f0`, ASCII `HELLO ZEPHPACKET`, anschließend CRC-16/IBM-SDLC niederwertiges Byte zuerst. Keine zusätzlichen Voranstellungen oder Endzeichen anhängen. |

Für den gemeinsamen Test bevorzugt abgeschirmt und passend gedämpft koppeln. Vor einer über Antenne bedienten Gegenstelle Standort, tatsächlichen Frequenzbereich einschließlich belegter Bandbreite, Geräteeignung, ERP, Kanalzugang und Airtime-Regel für den konkreten Betrieb prüfen. In Deutschland enthält Vfg. 91/2025 für nicht näher spezifizierte SRD im Teilband 869,4–869,65 MHz maximal 500 mW ERP und Frequenzzugangs-/Störungsminderungsvorgaben oder alternativ höchstens 10 % Arbeitszyklus. Das Beispiel ist keine Freigabe für ein gespeichertes Preset oder für einen Aufbau. Bei einem gesonderten Amateurfunkversuch gelten die dortigen Frequenz-, Zulassungs- und Rufzeichenregeln. [Bundesnetzagentur Vfg. 91/2025, Tabellen 2 und 3](https://www.dsc.bund.de/DE/Fachthemen/Telekommunikation/Frequenzen/Allgemeinzuteilungen/_DL/vfg91_2025.pdf?__blob=publicationFile&v=2) · [AFuV](https://www.gesetze-im-internet.de/afuv_2005/BJNR024200005.html)

## Build reproduzieren

Linux x86_64, ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a`, MCUboot `4ad66c8fcea2bb80156274d25df0d239e2142d02`, West 1.5.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1 und Zephyr SDK 1.0.1 mit Xtensa GCC 14.3.0. Die restlichen Module und Blob-Prüfsummen stammen aus der [gepinnten 0A-Baseline](../baseline/README.md).

```bash
export ZEPHYR_SDK_INSTALL_DIR=/pfad/zum/zephyr-sdk-1.0.1-mit-xtensa
export SOURCE_DATE_EPOCH=1796601600 TZ=UTC
candidate=$(integration/zephyr/prepare-candidates.sh /pfad/zu/ZInkCore /pfad/zur/0A-West-Baseline)
integration/zephyr/build-candidates.sh "$candidate" heltec-acceptance
```

App und Bootloader liegen unter `zp-heltec-dual-acceptance/{zephcore,mcuboot}/zephyr/`. Die exakten Lieferhashes stehen im [Buildmanifest](heltec-acceptance.sha256).
