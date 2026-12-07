# Heltec V3 – P1-Diagnose für SX1262-CAD und Recovery

Ausgangscommit `b41cc66c18f5852ccc30e4c7252fe8e596828909`, Entwicklungsbranch `codex/heltec-sx1262-p1-diagnosis`. Der Diagnose-Build heißt `heltec-sx1262-p1`. Das fokussierte unabhängige Review war vor dem freigegebenen Gerätelauf abgeschlossen. Der Gerätebefund und die gezielte Korrektur sind getrennt dokumentiert.

## Gezielte Korrektur der beiden Statusprüfungen

Command-Status 1 wird für das native `GetIrqStatus` bei CAD ausschließlich zusammen mit dem beobachteten Chipmodus `STBY_RC` akzeptiert. Die nachgelagerte Prüfung von Standby, IRQ-Wort und Fristen bleibt bestehen. Dieselbe begrenzte Kompatibilität gilt bei `GetStatus` in der bestehenden Standby-Prüfung für CAD und Recovery. Status 1 wird weiterhin roh protokolliert und bleibt laut Datenblatt RFU. Die künstlichen Gegenproben halten andere Chipmodi, unpassende IRQ-Wörter und gemeldete Befehlsfehler abgewiesen. Es gibt keine zusätzlichen SPI-Übertragungen. [Fix-Prüfsummen](heltec-sx1262-cad-fix.sha256)

Das unabhängige Review hat die App mit SHA-256 `459377238f45f30e70b53726eb1a625734d1d1514ef69157164fb0e09ff1727a` für den kontrollierten RX/CAD-Lauf freigegeben. Der Quellvergleich der erzeugten Treiber zeigt nur Änderungen an den beiden Statusprüfungen und ihren Kommentaren. App-Kconfig und MCUboot stimmen mit dem bisherigen Diagnose-Build überein. Das Fix-ELF enthält die Sperren für reguläres LoRa-TX, Testträger und CAD mit TX-Exit. [Gezielte Nachweise](../TEST_STRATEGY.md#sx1262-korrektur-für-command-status-1)

### Heltec-Geräteprüfung der Korrektur

Esptool 5.6.0 bestätigte auf dem Heltec V3 den installierten bisherigen App- und MCUboot-Hash. Geschrieben wurde die überprüfte Fix-App bei `0x10000`. Esptool bestätigte den geschriebenen Hash. Nach dem passiven Start wurde `probe.interval` bei 869,618 MHz, 62,5 kHz, SF8 und CR 4/8 einmal von 0 auf 15 s gesetzt.

| Geräteereignis | Uptime | Beobachtung |
| --- | ---: | --- |
| MeshCore-Statistik vor der ersten CAD-Probe | 13 s | 2 empfangene Flood-Pakete |
| Token 1 mit IRQ-Wort `0x0080` | 24,380 s | `CAD_CLEAR` und `STANDBY`, beide Rückgabe 0 |
| Erste Statistik nach Token 1 | 25 s | 5 empfangene Flood-Pakete |
| Weitere Statistik nach Token 1 | 38 s | 8 empfangene Flood-Pakete |
| Token 2 mit IRQ-Wort `0x0180` | 39,3758 s | `CAD_BUSY` und `STANDBY`, Standby-Rückgabe 0 |

Damit sind mindestens drei zusätzliche MeshCore-Pakete nach dem CAD_CLEAR belegt. Nach dem CAD_BUSY stieg der Zähler im selben Boot zwischen Uptime 95 s und 113 s von 8 auf 10. Zu diesem Zeitpunkt belegte die lokale CAD-Statistik weitere abgeschlossene Proben. Beide CAD-Befunde wurden bestätigt. Der UART zeigte im Messfenster keinen CAD- oder Recovery-Fehler. Die BLE-Zähler meldeten null RX-Fehler, null TX-Pakete und null TX-Airtime bei Uptime 38 s. Der Fix bleibt installiert und `probe.interval=15` wurde lokal zurückgelesen. Der Nachweis nutzt bestehenden Kanalverkehr. Es wurde kein Testpaket gesendet und keine separate HF-Messung durchgeführt.

## Kontrollierter Gerätelauf am 7. Dezember 2026

Das unabhängige Review von `1a634d731480beab6a901793192db9e18f08e170` fand keinen blockierenden Befund für den RX/CAD-only-Lauf. Die Nachprüfung reproduzierte je 14 Vergleichsfälle bei 10.000 und 32.768 Ticks/s regulär und mit ASan/UBSan. Der frische Heltec-Build lieferte App und MCUboot bytegleich zur Auslieferung. Die ELF-Prüfung bestätigte die physischen TX-Sperren. Der Lauf enthielt keine separate HF-Messung.

Der private 8-MiB-Flash-Abzug bestätigte den bisherigen App- und MCUboot-Hash sowie den leeren Slot-1-Trailer. Auf dem Heltec V3 mit ESP32-S3 Revision 0.2 wurde ausschließlich die geprüfte Diagnose-App bei `0x10000` geschrieben. Esptool bestätigte den geschriebenen Hash. Nach dem Diagnose-Banner begann das Messfenster mit der einmaligen lokalen Aktivierung von `probe.interval 15` aus dem gespeicherten Zustand 0. Das aktive Profil war 869,618 MHz, 62,5 kHz Bandbreite, SF8 und CR 4/8. CAD verwendete vier Symbole. Der Lauf verwendete vorhandenen Kanalverkehr und keinen Prüf-Sender.

| Ablauf für Token 1 | Messwert | Treiberentscheidung |
| --- | --- | --- |
| `SetCad` und DIO1 | BUSY vor und nach SPI jeweils 0, SPI 0. Die Flanke lag 23.900 µs nach der oberen Startgrenze bei 16.384 µs Mindestzeit. Die Entscheidung lag 174.900 µs vor der Dispatch-Grenze. | Start und Flanke lagen in den geprüften Grenzen. |
| CAD-Schritt 8, `GetIrqStatus` | BUSY 0, SPI 0, Rohantwort `a2 a2 00 80`. Statusbyte `0xa2`, Command-Status 1, IRQ-Wort `0x0080` mit `CAD_DONE`. | Der Filter akzeptiert 2 oder 6. Er liefert hier `-EIO`, übernimmt das IRQ-Wort nicht und der Executor sperrt RX und CAD wegen verlorenem IRQ-Nachweis. |
| Recovery-Schritte 13, 14, 16, 17 | `SetStandby`, DIO-Maskierung und `ClearIrqStatus` jeweils 0. DIO1 danach 0. | Diese vier Prüfungen bestanden. |
| Recovery-Schritt 15, `GetStatus` | BUSY 0, SPI 0, Statusbyte `0x22`. Modus 2 entspricht `STBY_RC`, Command-Status ist erneut 1. | Die kombinierte Standby-/Command-Statusprüfung liefert `-EIO`. Der Wiederanlauf bleibt gesperrt. |

Das beobachtete Command-Status-Feld 1 ist im Semtech-Datenblatt RFU. Gemessen ist die Ablehnung durch die zwei bestehenden Statusprüfungen. Die allgemeine Bedeutung von 1 bleibt offen. Physische Funkruhe erfordert einen separaten HF-Nachweis. [Semtech SX1261/2 Rev. 2.2, Tabellen 13-29, 13-30 und 13-76](https://resource.heltec.cn/download/WiFi_LoRa_32_V4/datasheet/SX1261_2%20V2-2.pdf)

Das Messfenster lief von 21:11:54,952 bis 21:12:27,981 Uhr MEZ. Beide P1-Datensätze wurden vollständig exportiert. Danach wurde `probe.interval 0` gespeichert und der Heltec separat neu gestartet. Beim Rücklesen war der Wert 0. Bis Uptime 54 s empfing der Companion zwei MeshCore-Flood-Pakete und zählte einen RX-Fehler. MeshCore-TX und TX-Airtime blieben null. Der Diagnose-Build bleibt im Dauerempfang installiert.

## Befund am bisherigen Kandidaten

Im UART-Mitschnitt des Abnahmekandidaten vom 7. Dezember 2026 folgten bei Token 1 auf den SPI-Handoff und die Command-Rückkehr bei 9.361.100 µs eine erfasste DIO-Flanke bei 9.381.000 µs und `CAD_ERROR -5` sowie `CAD/LOCKED -5` bei 9.381.400 µs. Die erste `CONFIG/LOCKED -5`-Meldung folgte bei 9.384.300 µs. Zwischen Flanke und CAD-Fehler fehlt das Ereignis für ein bestätigtes IRQ-Wort. Im vorhandenen Code wird dieses Ereignis auch bei einem später gescheiterten Standby-Statuscheck ausgegeben, sofern der IRQ-Read erfolgreich war. Damit ist der IRQ-Snapshot der erste im Mitschnitt eingrenzbare Prüfpunkt. Die Aufzeichnung enthält keine Rohantwort und erlaubt keine eindeutige Unterscheidung zwischen BUSY-, SPI- und Statusfehler.

Der Treiber taktet unter NSS vier Bytes. `GetIrqStatus` liefert laut Tabelle 13-30 RFU in Byte 0, Status in Byte 1 und das IRQ-Wort in Byte 2 und 3. Der Treiber prüft Bits 3:1 von Byte 1 und akzeptiert die Werte 2 und 6. Tabelle 13-76 benennt sie als verfügbare Daten beziehungsweise abgeschlossenes TX-Kommando. Die Offline-Injektion `af 20 00 80` zeigt einen erfolgreichen Transfer mit dem erwarteten CAD_DONE-Bit, den der bestehende Filter wegen Command-Status 0 verwirft. Status 0 ist im Datenblatt reserviert. Im späteren Gerätemitschnitt trat dieselbe Ablehnung mit Command-Status 1 auf. [Semtech SX1261/2 Rev. 2.2, §§ 13.3.3, 13.5.1](https://resource.heltec.cn/download/WiFi_LoRa_32_V4/datasheet/SX1261_2%20V2-2.pdf)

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
