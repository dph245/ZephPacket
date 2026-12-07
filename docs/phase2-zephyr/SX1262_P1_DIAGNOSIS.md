# Heltec V3 – P1-Diagnose für SX1262-CAD und Recovery

Ausgangscommit `b41cc66c18f5852ccc30e4c7252fe8e596828909`, Entwicklungsbranch `codex/heltec-sx1262-p1-diagnosis`. Der Diagnose-Build heißt `heltec-sx1262-p1`. Die praktische Abnahme bleibt bis zur Ursachenklärung angehalten. Vor dem Flashen stehen das fokussierte unabhängige Review und die Gerätefreigabe durch den Product Owner aus.

## Befund am bisherigen Kandidaten

Im UART-Mitschnitt des Abnahmekandidaten vom 7. Dezember 2026 folgten bei Token 1 auf den SPI-Handoff und die Command-Rückkehr bei 9.361.100 µs eine erfasste DIO-Flanke bei 9.381.000 µs und `CAD_ERROR -5` sowie `CAD/LOCKED -5` bei 9.381.400 µs. Die erste `CONFIG/LOCKED -5`-Meldung folgte bei 9.384.300 µs. Zwischen Flanke und CAD-Fehler fehlt das Ereignis für ein bestätigtes IRQ-Wort. Im vorhandenen Code wird dieses Ereignis auch bei einem später gescheiterten Standby-Statuscheck ausgegeben, sofern der IRQ-Read erfolgreich war. Damit ist der IRQ-Snapshot der erste im Mitschnitt eingrenzbare Prüfpunkt. Die Aufzeichnung enthält keine Rohantwort und erlaubt keine eindeutige Unterscheidung zwischen BUSY-, SPI- und Statusfehler.

Der Treiber taktet unter NSS vier Bytes. `GetIrqStatus` liefert laut Tabelle 13-30 RFU in Byte 0, Status in Byte 1 und das IRQ-Wort in Byte 2 und 3. Der Treiber prüft Bits 3:1 von Byte 1 und akzeptiert die Werte 2 und 6. Tabelle 13-76 benennt sie als verfügbare Daten beziehungsweise abgeschlossenes TX-Kommando. Die Offline-Injektion `af 20 00 80` zeigt einen erfolgreichen Transfer mit dem erwarteten CAD_DONE-Bit, den der bestehende Filter wegen Command-Status 0 verwirft. Status 0 ist im Datenblatt reserviert. Ob diese Konstellation tatsächlich am Heltec auftritt, bleibt bis zum Gerätemitschnitt offen. [Semtech SX1261/2 Rev. 2.2, §§ 13.3.3, 13.5.1](https://resource.heltec.cn/download/WiFi_LoRa_32_V4/datasheet/SX1261_2%20V2-2.pdf)

## UART-Ausgabe lesen

Zwei statische Slots sichern bis zum Neustart den ersten CAD-Fehler und den ersten gescheiterten Wiederherstellungs- oder Abschlussversuch. Die synchronen Versuche verwenden feste Arbeitsdaten auf dem Stack unter dem nativen Chip-Mutex. Der GPIO-ISR erhält keine neuen Diagnosezugriffe. Der bestehende UART-Worker exportiert die Slots nach Veröffentlichung in Abschnitten. Weitere CAD- und Recovery-Fehler werden bis `INT32_MAX` gezählt. Der Worker meldet die Zähler ab dem ersten Treffer und beim Überschreiten von Zweierpotenzen. Nach dem ersten gesicherten Recovery-Fehler werden die ausführlichen Meldungen weiterer Konfigurations-Recovery-Fehlschläge durch diese Summen ersetzt. Auch verschiedenartige spätere Fehlschläge zählen zur jeweiligen Summe.

- `P1 CAD` gibt das ursprüngliche Ergebnis in `rc`, den API-Rückgabewert in `returned`, die Sperre und den zeitlich zuerst beobachteten fehlerhaften Schritt in `first` aus. `irq_valid=1` bedeutet, dass der Treiber das IRQ-Wort übernommen hat. `raw_len=4` belegt eine abgeschlossene IRQ-Leseübertragung auch dann, wenn `irq_valid=0` ist. Das rohe IRQ-Wort steht in den letzten beiden Bytes. `cmd_status` ist das geprüfte Feld, `check` der Rückgabewert der Chipstatusprüfung.
- `requested_symbols` ist der konfigurierte Wert mit dem bestehenden Default. `symbols` und die sieben Bytes in `params` beschreiben die vorbereiteten Parameter für SetCadParams, sofern `params_valid=1` gesetzt ist. Die SPI- und BUSY-Felder des Parametrierschritts belegen den tatsächlichen Verlauf. Die Bytes enthalten Symbolcode, Detektionsschwellen, Exit-Modus und Timeout.
- Zeitpunkte sind Uptime in µs. `dispatch`, `cutoff` und `minimum` bezeichnen Dispatch, inklusive Grenze und Mindestdauer. `handoff` ist der bestehende SPI-Handoff-Zeitpunkt. `start_upper`, `decision_upper` und `final_upper` sind die verwendeten oberen Tickgrenzen. `UINT64_MAX` bei `start_upper` bedeutet fehlende erfolgreiche Kommandorückkehr. Eine Entscheidungsgrenze von 0 bedeutet, dass der betreffende Test kurzgeschlossen oder übersprungen wurde. `edge` gilt bei `edge_valid=1` und verwendet die untere Tickgrenze. Ein nachträglicher DIO-Pegel stammt nur aus einem bereits vorhandenen GPIO-Lesezugriff.
- `P1 RECOVERY` verbindet den ersten Fehlschlag per `token` mit dem CAD. `origin=0` bedeutet Stopp nach CAD-Fehler, `1` Abschluss nach einem CAD-Befund, `2` gescheiterte Übernahme von RX, `3` Konfigurationsversuch bei aktiver Sperre. `cause` ist das jeweilige Auslösergebnis. Token 0 steht für einen Fehler vor Tokenvergabe oder ohne CAD-Bezug. Der Zeitstempel eines Schrittes stammt vom Ende seines Aufrufs.
- In `seen` stehen die Bits 0 bis 7 für BUSY vor SPI, SPI, BUSY nach SPI, Chipstatusprüfung, Rückgabewert des Schrittes, GPIO-Armierung, DIO1-Lesewert und GPIO-Maskierung nach fehlgeschlagenem Armieren. Ein fehlendes Bit kennzeichnet einen ausgelassenen oder unerreichten Aufruf. So bleibt der originale negative DIO1-Lesewert sichtbar, auch wenn der Abschluss weiterhin `-EIO` liefert. Schritte ohne Beobachtung erscheinen im UART nicht.

| Schritt | Operation |
| --- | --- |
| 0–3 | RX verlassen, Vorbereitung SetStandby, SetCadParams, DIO maskieren |
| 4–7 | Vorbereitung IRQ-Clear, DIO1 lesen, DIO armieren und prüfen, SetCad |
| 8–12 | GetIrqStatus, GetStatus zum CAD-Befund, Entscheidung, abschließende Fristprüfung, begrenztes Folge-RX |
| 13–17 | Recovery SetStandby, DIO-Maskierung, GetStatus, ClearIrqStatus, DIO1-Pegelprüfung |
| 18 | Kein Teilschritt als erster Fehler markiert |

## Ein kontrollierter Gerätelauf

1. Erst nach unabhängigem Review und Freigabe durch den Product Owner. Board und bisheriges Profil mit dem Abnahmeprotokoll abgleichen und die dort beschriebene Sicherung vornehmen. Im Lieferverzeichnis `sha256sum -c SHA256SUMS` ausführen. App und MCUboot verwenden das bestehende Layout mit App bei `0x10000` und MCUboot bei `0x0`. Bei einem bereits bytegleichen MCUboot reicht der App-Flash. Das genaue Verfahren mit dem vorhandenen Layout steht in der Abnahmeanleitung. [Vorbereitung und USB](HELTEC_ACCEPTANCE.md#vorbereitung-und-usb)
2. Das ursprüngliche PHY, den ursprünglichen CAD-Probeintervallwert und weitere CAD-Einstellungen dokumentieren. Mit derselben Konfiguration, einem ruhigen Kanal und unbenutztem Referenzsender beginnen. UART0 mit 115200 Baud, 8N1 ab dem Start mitschneiden. Erwarteter Banner ist `ZephPacket heltec-sx1262-p1, BLE/UART, RX/CAD-only: LoRa TX and duty-cycle RX disabled`. Falls ein Logikanalysator am Prüfplatz vorhanden ist, BUSY, DIO1, NSS und SPI am ersten CAD und den folgenden Recovery-Kommandos mitschneiden.
3. Einen Start beobachten und die bestehende periodische Probe laufen lassen. Nach `P1 CAD complete` und, wenn bereits `P1 RECOVERY` erschienen ist, nach `P1 RECOVERY complete` mindestens zwei reguläre Wartungsintervalle abwarten. So bleibt eine später beginnende Konfigurations-Recovery im selben Mitschnitt sichtbar. Ist bis `max(60 s, probe.interval + 20 s)` ab Boot kein vollständiger Befund vorhanden, den Lauf beenden und den Teilmitschnitt sichern. Keine Wiederholung und kein erzwungener Recovery-Eingriff während dieses Laufs.
4. App-Hash, Boardrevision, aktive Funkparameter, vollständiges UART-Protokoll ab Banner und gegebenenfalls den zeitlich zugeordneten SPI-Trace sichern. Bei `raw_len=4` die vier Antwortbytes des ersten IRQ-Reads und das geprüfte Statusfeld mit der DIO-Flanke abgleichen. Für Recovery den ersten tatsächlich fehlgeschlagenen Teilschritt mit Rückgabewert, Zeit und Token festhalten.

## Vergleich und Reproduktion

Der parallel aus `b41cc66` frisch gebaute Abnahmekandidat reproduziert den alten App-Hash `6d0f50fc048698185f12151ae96175b1488375ae00e034196e8799ed3ae846a0`. Die MCUboot-Binärdatei ist bytegleich. Die aufgelösten App-Kconfig-Werte stimmen nach Ersetzen der beiden absoluten West-Pfade überein. Das Profil verwendet BLE, 120 Kontakte und UART, mit deaktiviertem Duty-Cycle-RX. Die neuen Aufzeichnungen erscheinen nur im Diagnoseprofil. [Prüfsummen](heltec-sx1262-p1.sha256)

| Linkerregion | Abnahme | Diagnose | Differenz |
| --- | ---: | ---: | ---: |
| FLASH | 655.012 B | 655.700 B | +688 B |
| IRAM | 95.804 B | 95.832 B | +28 B |
| DRAM | 308.016 B | 309.136 B | +1.120 B |

Die zwei statischen Datensätze belegen im ELF 736 B und 264 B. Die konfigurierten Main-/Workqueue-Stacks betragen wie zuvor 6.144/4.096 B. Die Zeitwirkung auf ESP32-S3 und Stack-Hochwasser bleiben der Geräteprüfung vorbehalten. Die Disassemblierung bestätigt die Ablehnung für synchrones TX, asynchrones TX und CW sowie die Sperre im HAL für SetTx, beide Testträgereinstiege und einen von CAD-only abweichenden Exit-Modus.

Die Build-Pins und die Toolchain entsprechen dem [Abnahmekandidaten](HELTEC_ACCEPTANCE.md#build-reproduzieren). In getrennten vorbereiteten West-Bäumen mit `SOURCE_DATE_EPOCH=1796601600 TZ=UTC` ausführen:

```bash
integration/zephyr/build-candidates.sh "$diagnosis" heltec-sx1262-p1
"$baseline_repo/integration/zephyr/build-candidates.sh" "$baseline" heltec-acceptance
```

Die Diagnose-App liegt unter `zp-heltec-sx1262-p1-dual/zephcore/zephyr/zephyr.signed.bin`, MCUboot unter `zp-heltec-sx1262-p1-dual/mcuboot/zephyr/zephyr.bin`. [Prüfbefehle](../TEST_STRATEGY.md#heltec-sx1262-p1-diagnose)
