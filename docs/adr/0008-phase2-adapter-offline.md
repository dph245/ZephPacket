# ADR-0008 – Gemeinsamer Offline-Adapter für SX1262 und LR1110

**7. Dezember 2026. P2-Korrektur zu `d48edee` zur unabhängigen Nachprüfung.** Die passive Basis ist `phase2-passive-reviewed` auf `ab8f42d5e9d0664b9ac48f818db0044dc056a501`. [ADR 0006](0006-phase2-offline-kandidaten.md) und [ADR 0007](0007-phase2-meshcore-rx.md) gelten für die Geräte-Builds weiter.

## Entscheidung

Der Adapter unter `integration/zephyr/active` läuft in `native_sim`. Der gemeinsame Teil verwendet den bestehenden Radio Manager und seinen Zephyr-IRQ-Weckpfad. Jeder simulierte Endpunkt hat einen Executor für SPI und Konfiguration. Die synchronisierte DIO-Ablage bindet die erste Flanke an Token und Operation. Die beiden Kennungen sind notwendig, weil derselbe Manager-Token zuerst für CAD und danach für TX gilt. Die ISR sendet keine SPI-Kommandos. Die chipabhängige Dekodierung läuft beim Executor. Vor dem Scharfschalten werden alte IRQs gelöscht, die DIO-Maske für CAD oder TX gesetzt und DIO-low geprüft. Der modellierte CAD-Start programmiert für beide Chips den Rückfall nach Standby und erhält Symbole und Schwellenwerte des simulierten Profils.

SX1262 liest IRQ und Modus getrennt. Damit bleibt ein eindeutiger IRQ-Befund bei Ausfall der Modusabfrage erhalten. LR1110 liest Status, Modus, Resetursache und IRQ-Wort in einem direkten SPI-Lesezugriff. Wenn die Antwort verloren geht oder eine Resetursache meldet, entwertet das die weitere Evidenz für die laufende Operation. Ein späterer sauberer Read kann das zuvor gelesene Resetfeld nicht wiederherstellen.

Der Executor sperrt weitere Trigger vor dem Stopp. Er übernimmt die Flanke vor oder während der Standby-Transaktion, schließt die Capture-Ablage und übernimmt ihren Befund vor dem IRQ-Clear. `TX_DONE` für T1 benötigt im Modell eine eigene RF-Endzeit. Für die Wiederfreigabe nach Stopp braucht es eine erfolgreiche Standby-Transaktion, bestätigten Chipmodus und den separaten Nachweis der Funkruhe. Bei gesperrtem synchronem Handoff kann das Modell `TX_NO_RF` liefern. Unsicherer Handoff, Timeout-Flag und Registerstille beweisen kein ausgebliebenes RF. Ein Zeitdomänenwechsel verwirft den Endzeitbezug.

## Korrekturen aus der unabhängigen Review

Der Executor registriert TX-Token und Watchdog vor der ersten vorbereitenden SPI-Transaktion. DIO-Capture öffnet erst nach erfolgreicher Vorbereitung. Die explizite Beobachtung vor der Vorbereitung belegt Nicht-Senden für das Token, wenn der Executor den einzigen synchronen TX-Handoff endgültig auslässt. Die Beobachtung behält ihren Zeitstempel auch dann, wenn der SPI-Fehler nach Auftrags- und IRQ-Frist zurückkehrt. Der Manager erhält die Nullbuchung und die Wiederherstellung getrennt über `stop_and_resolve`. Standby, Chipstatus, die unabhängige Ruhebestätigung sowie erneutes IRQ-Clear und DIO-low entscheiden über die Einsatzbereitschaft. Ein ausbleibender Ruhebeleg führt zum bestehenden Manager-Fehlerzustand. Beim CAD-Start führen Fehler in Parameterprogrammierung, IRQ-Clear, DIO-Routing und Startkommando über den CAD-Abbruch zur Wiederherstellung.

Die CAD-Startzeit hat einen eigenen Bezug. Im synchronen Modell ist die erfolgreiche Rückkehr des CAD-Kommandos eine obere Grenze für den Start. Eine zuvor erfasste Flanke oder eine Flanke vor Ablauf der Mindestdauer ab dieser Grenze liefert `CAD_ERROR`. Die Obergrenze für die Verarbeitung im Executor und der Capture-Timeout gelten ab Dispatch. Die exklusive TX-Startfrist wird vor dem Handoff erneut geprüft. Token und Operationskennung bleiben für CAD und TX maßgeblich.

## Gerätegrenze

Der SX1262-/LR1110-SPI-Ablauf läuft gegen einen synthetischen Endpunkt. DIO, RF-Ende, Funkruhe und TX-Handoff kommen aus diesem Modell. Es gibt keine Gerätebindung an SPI, BUSY, GPIO, PA oder RF-Switch. Die Companion-Builds enthalten weiterhin die passive Integration mit geschlossenem physischem TX-Einstieg.

Für die anschließende Gerätebindung muss der Radio Manager auch native RX-Rearm-, CAD-, Konfigurations- und Wiederherstellungspfade desselben Chips serialisieren. Der Adapter braucht eine zeitgebundene Capture-Übergabe unter dem konkreten GPIO-/IRQ-Treiber und eine qualifizierte Obergrenze für den verbleibenden Startpfad. Die Zuordnung von DIO zu RF-Ende und die Gültigkeit einer IRQ-Abfrage an der Standby-Kante sind Geräteprüfungen.

Der Dispatcher des ZInkCore-Pins behält seine Regeln für RX-Vorrang, Backoff, CAD und `cad.ceiling`. Für den künftig aktiven Pfad sind getrenntes Standalone-CAD und TX nach Manager-Admission vorgesehen. CAD muss auf beiden Chips in einen sicheren Modus ohne Folge-TX zurückfallen. Bei `cad.ceiling` darf ausschließlich die zusätzliche LBT-CAD-Prüfung entfallen. RX-Vorrang, Startfrist, Radiozustand, Neustartsperre und Airtime-Admission bleiben zwingend. Die aktive Abbildung von `cad.ceiling` im Radio Manager und der Vergleich seiner Zeitabläufe mit ZInkCore stehen aus. [Hardwareabnahme](../TEST_STRATEGY.md#hardwareabnahme-der-aktiven-adapter)
