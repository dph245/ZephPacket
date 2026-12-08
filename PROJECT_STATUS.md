# Projektstand

Stand 8. Dezember 2026.

- **Umgesetzt:** Portabler AX.25-Codec, PHY-geprüfte RX-Klassifikation, Radio Manager und native SPI-/DIO-Anbindung für RX und CAD. Die Treiberbasis `4d387af` wurde offline geprüft. Der folgende Heltec-Entwicklungsstand ergänzt die Gerätebefunde.
- **Am Heltec belegt:** Zwei BLE-Dual-RX-Observer lieferten je fünf MeshCore- und fünf AX.25-Referenzframes bytegenau einmal und verwarfen einen AX.25-FCS-Fehler bei gültiger LoRa-CRC. Der AX.25-UI-Einzelauftrag auf Heltec 1 erreichte SX1262-Chipabschluss, konservative Airtime-Buchung und gemeldeten RX-Rearm. [Dual-RX-Lauf](docs/phase2-zephyr/HELTEC_DUAL_RX.md) · [TX-Laborlauf](docs/phase2-zephyr/HELTEC_NATIVE_TX.md)
- **Offen:** Observer-Zustellung des nativen Einzelauftrags und nachfolgender MeshCore-Empfang im selben Lauf. Physische TX-Zeitmessung, regulärer MeshCore-/AX.25-TX, KISS und WA8DED stehen aus. Die passiven Images sperren TX im Code. Das separate Heltec-Laborimage erlaubt den gebundenen Einzelauftrag. Weitere Boards und Profile schrittweise nach benötigter Funktion prüfen. [Roadmap](ROADMAP.md)
- **Labor:** Heltec 1 trägt das TX-Laborimage. Heltec 2 und 3 sind RX-Observer. USB-Zuordnung und Gerätekennungen stehen im [Laborinventar](LAB.md).

## Entwicklungs- und Prüfverlauf

Die folgenden Abschnitte halten Befunde und Prüfbedingungen der jeweiligen Revision fest. Alte Review- und Freigabegrenzen beschreiben diese Etappen. Für neue Änderungen gilt die [aktuelle Teststrategie](docs/TEST_STRATEGY.md#nachweise-und-grenzen).

## Phase 2 – Nativer AX.25-TX auf Heltec V3

Heltec 2 und 3 sind als Dual-RX-Observer mit CAD auf 869,525 MHz eingerichtet. Heltec 1 bestätigte nach der einstündigen Neustartsperre `CAD_CLEAR`, `TX_DONE`, 600.000 µs Manager-Buchung und RX-Rearm für einen AX.25-UI-Einzelauftrag. Beim erwarteten TX-Eintrag brach das frühere RX-Mitschnittprogramm ab. Die vollständige Empfangsprüfung auf beiden Observern und der folgende MeshCore-Empfang werden nach der Mitschnittkorrektur separat nachgeprüft. Die synchronisierte RF-/SPI-/DIO-Qualifikation bleibt offen. [Sprint-2-Befund](docs/phase2-zephyr/HELTEC_NATIVE_TX.md) · [ADR 0010](docs/adr/0010-heltec-funktionaler-tx-labortest.md)

## Phase 2 – Dual-RX mit drei Heltec V3

Heltec 3 ist als zweiter Dual-RX-Observer neben Heltec 1 eingerichtet. Bei 869,525 MHz sendete Heltec 2 elf Referenzframes. Beide Empfänger lieferten je fünf MeshCore- und fünf AX.25-Frames exakt einmal. Beide belegten `phy_crc=ok fcs=bad` für `B01` und verwarfen den Frame. Während der Referenzfolge meldete jeder Empfänger drei `CAD_CLEAR` mit anschließendem Standby. Beide Empfänger bleiben auf dem Laborprofil mit `probe.interval=15`. Das vorherige Profil von Heltec 1 war 869,618 MHz bei 62,5 kHz, SF8, CR 4/8 und CAD-Offset −1. [Abnahme, Firmwarestände und Nachweise](docs/phase2-zephyr/HELTEC_DUAL_RX.md)

## Phase 2 – Zweiter Heltec als Referenzsender

Beim Antennenlauf am 7. Dezember war Heltec 1 der Empfangskandidat mit SX1262-CAD-Fix am physischen USB-Pfad `pci-0000:00:14.0-usb-0:8:1.0-port0`. Installiert war die Fix-App zu `ff72c2f061973855e9247ac02546e32cc8ab6571` mit SHA-256 `459377238f45f30e70b53726eb1a625734d1d1514ef69157164fb0e09ff1727a`. Die LoRa-TX-Sperre war aktiv. Ausgangsprofil war 869,618 MHz, 62,5 kHz, SF8, CR 4/8 bei `probe.interval=15`.

Heltec 2 hängt am physischen USB-Pfad `pci-0000:00:14.0-usb-0:4:1.0-port0`. Die abweichende ROM-Kennung wurde vor der autorisierten Löschung erneut geprüft. Beim damaligen Lauf war das nur auf UART-Befehl sendende Laborimage mit SHA-256 `a2a2aeb7c67c5d041617e8ce7ac795aac781731abb38512157661c5cc1bfa963` installiert. MCUboot war in beiden Geräten `a17c9d2abf131552b5be8fdf8dc49521b4ca275face3dc777297c8c98e8122a7`.

Die tatsächliche P1-Ursache ist der vom ersten SX1262 beobachtete Command-Status 1. Der frühere Treiber verwarf bei `GetIrqStatus` die Rohantwort `a2 a2 00 80` mit `CAD_DONE`. Die Recovery blieb bei `GetStatus=0x22` wegen desselben Statuswerts gesperrt, obwohl der Chip `STBY_RC` meldete. Der Fix akzeptiert 1 in beiden Prüfungen ausschließlich in `STBY_RC`. [Rohbefund und Fix](docs/phase2-zephyr/SX1262_P1_DIAGNOSIS.md#gezielte-korrektur-der-beiden-statusprüfungen)

Der kontrollierte Antennenlauf in Deutschland bei 869,525 MHz hat die gezählte Empfangsabnahme dieser Testfolge bestanden. Empfangen wurden 5/5 synthetische MeshCore-RAW-Pakete bytegleich über BLE und 5/5 AX.25-UI-Frames über UART, jeweils genau einmal. Die ausgesendete AX.25-FCS-Negativkontrolle blieb ohne Zustellung. Vier CAD_CLEAR mit Standby, null RX-Fehler und null LoRa-TX des Empfängers wurden beobachtet. Das ursprüngliche Empfangsprofil 869,618 MHz, `probe.interval=15` und der gesicherte CAD-Offset −1 wurden wiederhergestellt. Der Prüfsender bestätigte `LOCK`.

Als Nächstes eine größere gezielte Folge um CAD_BUSY und den Vergleich mit einem unveränderten AXLoRaTNC separat planen. Die Testquellen, Abbilder und gefilterten Messprotokolle sind in der [lokalen Übergabe](/home/oliver/.codex/visualizations/2026/12/07/01a251fe-bd6e-7523-8f9a-d1a01c0bea02/heltec-referenztest/UEBERGABE.md) gesichert. Der isolierte West-Baum und die privaten Originalprotokolle liegen in `.zp-ref-bench/`. [Prüfverfahren und Grenzen](docs/phase2-zephyr/HELTEC_ACCEPTANCE.md#gezählte-empfangsprobe-mit-zwei-heltec-v3)

## Phase 2 – Heltec-Passivabnahme mit aktivem CAD

Der Fix-Build zu `ff72c2f` empfing im 240-s-Passivlauf mit `probe.interval=15` 20 weitere MeshCore-Flood-Pakete. Im UART-Fenster wurden 13 CAD_CLEAR und zwei CAD_BUSY mit anschließendem Standby erfasst. Nach beiden CAD-Ausgängen sind weitere MeshCore-Pakete belegt. RX-Fehler, TX-Pakete und TX-Airtime blieben null. AX.25 bleibt am Gerät offen. Es gab keine verfügbare Prüfquelle und keinen gültigen AX.25-Empfang im Mitschnitt. [Teilabnahme und Grenzen](docs/phase2-zephyr/HELTEC_ACCEPTANCE.md#passivlauf-mit-dem-cad-statusfix-am-7-dezember-2026)

## Phase 2 – SX1262-CAD-Korrektur am Heltec

Der unabhängig geprüfte Fix akzeptiert den gemessenen Command-Status 1 an den beiden SX1262-Lesepunkten bei `STBY_RC`. Der Kontrolllauf bestätigte `CAD_CLEAR` und `CAD_BUSY`. Nach CAD_CLEAR stieg der MeshCore-RX-Zähler von 5 auf 8, nach CAD_BUSY von 8 auf 10. Der Heltec läuft mit Fix und `probe.interval=15`. Physischer LoRa-TX bleibt gesperrt. Der Nachweis gilt für das geprüfte Heltec-Profil. [Gerätebefund und Nachweise](docs/phase2-zephyr/SX1262_P1_DIAGNOSIS.md#heltec-geräteprüfung-der-korrektur)

## Phase 2 – Heltec P1-Diagnose

Das unabhängige Review hat `1a634d731480beab6a901793192db9e18f08e170` für einen kontrollierten RX/CAD-only-Lauf freigegeben. Der Heltec bestätigte den Fehler bei Token 1. `GetIrqStatus` liefert nach erfolgreichem BUSY-/SPI-Pfad `a2 a2 00 80` mit `CAD_DONE`. ZephPacket weist Command-Status 1 ab und sperrt RX/CAD. `GetStatus` liefert in der Recovery `0x22` mit `STBY_RC` und ebenfalls Command-Status 1. Auch diese Prüfung liefert `-EIO`. Nach Rückkehr zu `probe.interval=0` empfing derselbe Diagnose-Build wieder MeshCore-Pakete. [Messwerte und Befund](docs/phase2-zephyr/SX1262_P1_DIAGNOSIS.md#kontrollierter-gerätelauf-am-7-dezember-2026)

## Phase 2 – Erste kontrollierte Geräteabnahme

Der Entwicklungsbranch `codex/phase2-heltec-acceptance` bereitete die erste Heltec-V3-Geräteprüfung vor. Der zusätzliche RX-Recovery-Befund trifft auf `4d387af` zu. Der native SX1262-/LR1110-Treiber kann RX/CAD nach einem Fehler asynchron sperren. Der Companion übersprang bei unveränderten Parametern die Neukonfiguration, obwohl der Treiber sie voraussetzte. Beide Cache-Shortcuts fragen jetzt die unter dem Treiber-Mutex geprüfte Gültigkeit ab. Der bestehende Wartungslauf stößt bei gesperrtem RX die vorhandene Wiederanlaufsequenz mit mindestens einer Sekunde Abstand zwischen Wartungsversuchen an. Der Treiber gibt RX/CAD erst nach bestätigter Recovery und erfolgreicher Konfiguration frei. [ADR 0009](docs/adr/0009-phase2-hardware-binding.md#heltec-abnahmekandidat-und-rx-recovery)

Der Kandidat `heltec-acceptance` verwendet MCUboot, den bestehenden MeshCore-BLE-Companion mit 120 Kontakten und das Dual-RX-Profil. USB gibt die klassifizierten AX.25-Frames mit bestätigter FCS und Empfangsmetadaten aus. Der getrennte BLE-Prüfclient liest bestehende Companion-Daten. Der Offline-Generator erzeugt einen synthetischen AX.25-UI-Frame mit `HELLO ZEPHPACKET`. [Anleitung und Referenzsender](docs/phase2-zephyr/HELTEC_ACCEPTANCE.md) · [Prüfsummen](docs/phase2-zephyr/heltec-acceptance.sha256)

| Evidenz | Ergebnis |
| --- | --- |
| Host und simulierte Fehler | CTest 7/7 in Release und 7/7 mit ASan/UBSan. RX-Recovery reproduziert den Cachefehler auf `4d387af`. Mit der Korrektur bestehen SX1262- und LR1110-Recovery-Modelle auch mit ASan/UBSan. Gezielte native CAD- und LR1110-Harnesses bestanden. |
| MeshCore-Regression | Gepinnter RX-Replay 270/270. Gültige MeshCore-Frames bleiben bei der Übergabe bytegleich und einmalig. BLE-Abfragen und Reconnect wurden mit simuliertem GATT geprüft. |
| Build und statische Prüfung | Drei Heltec-BLE-Builds. Der Abnahme-Build hat 120 Kontakte, ausgeschaltetes Duty-Cycle-RX, BLE und UART-Diagnose. Das App-ELF enthält die Sperren für native TX-Aufrufe und die physischen SX1262-TX-Einstiege. |
| Geräte und HF | Dieser Zwischenstand enthielt nur Offline-Befunde. BLE/USB im Betrieb, tatsächlicher AX.25- und MeshCore-Empfang, Wiederanlauf unter Gerätefehlern, Funkruhe und Ressourcen unter Last bleiben Gegenstand dieser Abnahme. |

[Prüfbefehle und Grenzen](docs/TEST_STRATEGY.md#heltec-ble-abnahmekandidat)

## Phase 2 – Native SPI-/DIO-Anbindung vor dem Offline-Review

Die gezielte Nacharbeit zu `0b59edebf99cee9a9f23da64729d0489f683ac2a` steht auf `codex/phase2-hardware-binding` zur unabhängigen Nachprüfung. Der LR1110 erhält den aus `HEADER_ERROR` abgeleiteten Pufferkorrekturbedarf über getrennte IRQ-Durchläufe derselben RX-Operation. Der SSD16xx reicht BUSY-GPIO-Lesefehler weiter. Bei betroffenem Flush oder Vollrefresh bleibt der Bildcache bis zur erfolgreichen Wiederherstellung ungültig. [ADR 0009](docs/adr/0009-phase2-hardware-binding.md) · [Prüfnachweise](docs/TEST_STRATEGY.md#nacharbeit-zu-0b59ede)

Beide permanenten Regressionen reproduzieren den jeweiligen Fehler auf `0b59ede` und bestehen auf der Korrektur.

| Prüfung | Ergebnis |
| --- | --- |
| Host und native Treiber | Release und ASan/UBSan je 7/7 CTest und 20/20 Treiber-Harness-Läufe. Separater Bibliotheksbuild bestanden. |
| Zephyr-Simulator | 21/21 je Lauf bei 10.000 Ticks/s. 7/7 native CAD-Fälle bei 32.768 Ticks/s. Die 14 älteren Fälle derselben Tickrate liefern separat neun Erfolge und fünf bekannte Timing-Fehlschläge. |
| MeshCore-Regression | 47 Boardmanifeste ohne Fehler, 268/268 originale ZInkCore-Hostfälle, 270/270 mit RX-Replay und 12/12 gespeicherte 0A-Image-Hashes. |
| Companion-Builds | 16/16 Pristine-Builds. T1000-E +32 bis +128 B Flash, statische RAM-Belegung gleich. TX-Ablehnung in allen 16 App-ELFs geprüft. |

Die RX-/CAD-only-Geräteabnahme bleibt zurückgestellt. Physischer LoRa-TX bleibt gesperrt. LR1110-Duty-Cycle-RX bleibt für die Geräteabnahme deaktiviert. Die RTC-Taktquelle und die beobachteten sporadischen BLE-Companion-Antwortausfälle am T1000-E gehören in die gesonderte Prüfung von Duty-Cycle-RX. [Prüfauftrag](docs/phase2-zephyr/HARDWARE_REVIEW.md#zurückgestellt-lr1110-duty-cycle-rx-auf-t1000-e)

### Historischer Prüfstand zur Review von 2de027f

Auf `codex/phase2-hardware-binding` steht die Nacharbeit zu `2de027f897cf19aca9363708c1443ae0eaf9ea93`. LR1110-Recovery verlangt bestätigte Board- und Modembefehle und wiederholt bei Fehlern den vollständigen Aufbau. Der IRQ-Pfad sichert gültige Bits vor dem selektiven Clear und liest neue Ereignisse nach. Fehlende Evidenz sperrt RX/CAD und ist diagnostisch sichtbar. Beim M1 erzwingt ein fehlgeschlagener Vollrefresh eine Wiederherstellung auch für den zuletzt erfolgreich gespeicherten Bildhash. [Befehlsmatrix](docs/phase2-zephyr/LR1110_COMMANDS.md) · [ADR](docs/adr/0009-phase2-hardware-binding.md)

| Prüfung | Ergebnis |
| --- | --- |
| Permanente Regressionen | Acht gezielte Fehlschläge auf `2de027f`, acht Erfolge auf der Korrektur. Native Treiber-Harnesses 18/18 regulär und 18/18 mit ASan/UBSan. |
| ZephPacket-Host | Release und ASan/UBSan je 7/7 CTest, separater Bibliotheksbuild bestanden. Kein CTest übersprungen. LeakSanitizer deaktiviert. |
| Zephyr-Simulator | 21/21 in allen vier Läufen bei 10.000 Ticks/s. Bei 32.768 Ticks/s 7/7 native CAD-Fälle. Separat 14 ältere Fälle bei 32.768 Ticks/s auf beiden Revisionen, je neun bestanden und fünf bekannte Timing-Assertions fehlgeschlagen. |
| MeshCore-Regression | 47 Boardmanifeste ohne Fehler. 268/268 gepinnte ZInkCore-Hostfälle, 270/270 mit RX-Replay und 12/12 gespeicherte 0A-Hashwerte. |
| Companion-Builds | 16/16 Varianten für M1, T1000-E, Heltec BLE und Heltec Wi-Fi. [Ressourcen und ELF-Sperrbelege](docs/RESOURCE_BUDGET.md#nachprüfung-von-2de027f) |
| Gerätegrenze | RX-/CAD-only bleibt bis zur unabhängigen Nachprüfung zurückgestellt. Physischer LoRa-TX bleibt gesperrt. Gerätezugriff, Flashen und HF waren nicht Teil des Prüfstands. |

[Prüfbefehle, Revisionen und Toolchain](docs/TEST_STRATEGY.md#nachprüfung-von-2de027f)

### Historischer Prüfstand zur Review von 7373fbf

Auf `codex/phase2-hardware-binding` steht die Nacharbeit zur unabhängigen Review von `7373fbfc4b5eb3f0a48751c3d44ef339091d9b2e`. Der LR1110 verlangt Chipbestätigung für DIO1-Routing und IRQ-Clear, propagiert Fehler in alle drei RX-Pfade und gibt RX/CAD erst nach geprüfter Recovery und Konfiguration wieder frei. Die Resetursache wird vor der expliziten Quittierung gesichert. Beim M1 gibt SSD16xx NSS-Freigabefehler weiter. Die E-Paper-Oberfläche übernimmt den Bildhash erst nach erfolgreichem Refresh. [ADR](docs/adr/0009-phase2-hardware-binding.md) · [Hardwareabnahmeplan](docs/phase2-zephyr/HARDWARE_REVIEW.md)

| Prüfung | Ergebnis |
| --- | --- |
| Review-Reproduktionen | Vier gezielte Läufe zu drei Befunden schlagen auf `7373fbf` an den erwarteten Assertions fehl. Auf der Korrektur bestehen alle zehn nativen Läufe regulär und mit ASan/UBSan, einschließlich CAD bei beiden Tickraten. |
| ZephPacket-Host | Release 7/7 und ASan/UBSan 7/7 CTest mit `-Werror`. Separater Bibliotheksbuild bestanden. Kein CTest übersprungen. LeakSanitizer deaktiviert. |
| Zephyr-Simulator | 21/21 je Lauf bei 10.000 Ticks/s in MeshCore-only und Dual, regulär und mit ASan/UBSan. Bei 32.768 Ticks/s zusätzlich 7/7 native CAD-Fälle mit 14 abgewählten älteren Fällen. |
| MeshCore-Regression | 47 Manifeste ohne Fehler, 268/268 originale ZInkCore-Hostfälle, 270/270 mit RX-Replay sowie 12/12 gespeicherte 0A-Image-Hashes. |
| Companion-Builds | 16/16 Varianten für M1, T1000-E, Heltec BLE und Heltec Wi-Fi, beide Profile und beide Ring-Modi. [Ressourcen und ELF-Nachweise](docs/RESOURCE_BUDGET.md#nachprüfung-von-7373fbf) |
| Gerätegrenze | Die RX-/CAD-only-Abnahme bleibt bis zur unabhängigen Review gesperrt. Physischer LoRa-TX bleibt gesperrt. Diese Nacharbeit lief vollständig offline. |

[Prüfbefehle, Revisionen und Toolchain](docs/TEST_STRATEGY.md#nachprüfung-von-7373fbf)

### Historischer Prüfstand zur Review von ec07e21

Die Nacharbeit zu `ec07e217cae7e7e3c507587fbecd362af46d46b5` steht auf `codex/phase2-hardware-binding` zur unabhängigen Nachprüfung. Der LR1110 verlangt bestätigtes DIO1-Routing und eine geprüfte GPIO-Flanke für Dauer-RX, Duty-Cycle-RX und begrenztes Folge-RX. Fehler sperren den Kandidaten bis zur Wiederherstellung und erneuten Konfiguration. Der nRF-SPIM-Pfad kontrolliert treiber- und HAL-gesteuertes NSS unter Busbesitz und sperrt weitere Transfers bei fehlgeschlagener Deassertion. [ADR](docs/adr/0009-phase2-hardware-binding.md) · [Hardwareabnahmeplan](docs/phase2-zephyr/HARDWARE_REVIEW.md)

| Prüfung | Ergebnis |
| --- | --- |
| Review-Reproduktionen | Die beiden permanenten Fälle schlagen auf `ec07e21` an den erwarteten Assertions fehl und bestehen auf der Korrektur. Die vorhandenen LR1110-, SPIM- und CAD-Vertragstests bestehen. |
| ZephPacket-Host | Release 7/7 und ASan/UBSan 7/7 CTest mit `-Werror`. Separater Bibliotheksbuild bestanden. Kein CTest übersprungen. LeakSanitizer deaktiviert. |
| Zephyr-Simulator | 21/21 je Lauf bei 10.000 Ticks/s in MeshCore-only und Dual, regulär und mit ASan/UBSan. Bei 32.768 Ticks/s zusätzlich 7/7 native CAD-Fälle. Für diesen Zusatzlauf sind 14 ältere Fälle abgewählt. |
| MeshCore-Regression | 47 Manifeste ohne Fehler, 268/268 originale ZInkCore-Hostfälle, 270/270 mit RX-Replay sowie 12/12 gespeicherte 0A-Image-Hashes. |
| Companion-Builds | 16/16 Varianten für M1, T1000-E, Heltec BLE und Heltec Wi-Fi, beide Profile und beide Ring-Modi. [Ressourcen und ELF-Nachweise](docs/RESOURCE_BUDGET.md#nachprüfung-des-lr1110-kandidaten-gegen-ec07e21) |
| Gerätegrenze | Die RX-/CAD-only-Abnahme bleibt zurückgestellt. Physischer LoRa-TX bleibt gesperrt. Es gab keinen Gerätezugriff, kein Flashen und keine HF-Aussendung. |

[Prüfbefehle, Revisionen und Toolchain](docs/TEST_STRATEGY.md#nachprüfung-von-ec07e21)

## Phase 2 – Nachprüfung der Offline-Adapter

Die Korrektur der beiden P2-Befunde aus der unabhängigen Review von `d48edee617ccb977e901df9328d77819313ef7d6` steht auf `codex/phase2-active-adapters` zur Nachprüfung. Ein Fehler während der TX-SPI-Vorbereitung endet mit belegtem Nicht-Senden und null Airtime, auch jenseits der Auftrags- und IRQ-Frist. Der Manager führt den Stopp aus und sperrt bei fehlender Ruhebestätigung die weitere Admission. Der CAD-Adapter prüft die Mindestdauer ab dem spätestens bei erfolgreicher Kommandorückkehr erfolgten Modellstart. Die Executor-Obergrenze beginnt weiterhin mit Dispatch. [ADR 0008](docs/adr/0008-phase2-adapter-offline.md)

| Prüfung | Ergebnis |
| --- | --- |
| Review-Reproduktionen | Gegen `d48edee` schlagen beide neuen Reproduktionen an. Die Korrektur deckt für beide Chipmodelle 7,2 ms ClearIrqStatus gegen 7 ms Auftragsfrist sowie CAD_DONE unmittelbar nach 300 µs SPI-Vorbereitung ab. |
| ZephPacket-Host | Release 7/7 und ASan/UBSan 7/7 CTest. Separater Bibliotheksbuild bestanden. |
| ZInkCore | 47/47 Manifeste, 268/268 originale Hostfälle, 270/270 mit RX-Replay sowie 12/12 gespeicherte 0A-Image-Hashes. |
| Zephyr-Simulator | 14/14 je Profil auf `native_sim/native/64`, auch im getrennten Simulatorlauf mit ASan/UBSan. Passive Referenz separat 6/6 je Profil. |
| Companion-Targets | Acht Pristine-Builds, 16/16 Prüfsummen des Review-Manifests und 12/12 passive App-Hashes. Alle vier Heltec-App-/MCUboot-Paare und die zugehörigen Konfigurationen sind im frischen Paarvergleich bytegleich. Keine Simulatoradapter-Symbole in den acht Apps. [Artefaktvergleich](docs/RESOURCE_BUDGET.md#adapter-reviewstand-gegen-die-passive-freigabe) |

Dieser Offline-Stand enthielt keinen physischen TX-Pfad. Er belegte die Trennung von Auftragsabschluss und Hardwarewiederherstellung sowie den operationsbezogenen Zeitbezug. [Prüfbefehle und Plattform](docs/TEST_STRATEGY.md#offline-abnahme-der-aktiven-adapter)

## Phase 2 – SX1262 und LR1110 im Zephyr-Simulator

Historischer Reviewstand `d48edee`.

`codex/phase2-active-adapters` enthält den Startcommit `d2038b5` und die freigegebene passive Basis als Merge. Der gemeinsame Offline-Adapter testet SX1262- und LR1110-SPI-Antworten, IRQ-Zuordnung, exklusiven Besitz im Modell und Synchronisation des Stopps. Modellereignisse liefern physisches Ende, Funkruhe und verhinderten TX-Handoff. Die Firmware-Kandidaten halten den physischen TX-Einstieg geschlossen. [ADR 0008](docs/adr/0008-phase2-adapter-offline.md)

| Prüfung | Ergebnis |
| --- | --- |
| ZephPacket-Host | Release 7/7 und ASan/UBSan 7/7 CTest. Separater Bibliotheksbuild bestanden. 22 IRQ-Decoderfälle aus `d2038b5` sind Teil von CTest. |
| ZInkCore | 47/47 Manifeste, 268/268 originale Hostfälle, 270/270 mit RX-Replay sowie 12/12 gespeicherte 0A-Image-Hashes. |
| Zephyr-Simulator | Je Profil 11/11 mit beiden Chipmodellen auf `native_sim/native/64`, auch im getrennten Simulatorlauf mit ASan/UBSan. Die bisherigen sechs Tests bleiben erhalten. |
| Companion-Targets | Acht Pristine-Builds. App-Images und statische Ressourcen entsprechen der passiven Freigabe. [Ressourcen und Artefakte](docs/RESOURCE_BUDGET.md#adapter-reviewstand-gegen-die-passive-freigabe) |

Physische SPI-/DIO-/BUSY-Anbindung, T1-Qualifikation, Funkruhe, CAD-/Startgrenzen und die aktive Semantik von `cad.ceiling` bleiben offen. [Reproduktion](docs/TEST_STRATEGY.md#offline-abnahme-der-aktiven-adapter) · [Hardwareabnahme](docs/TEST_STRATEGY.md#hardwareabnahme-der-aktiven-adapter)

| Prüfung | Ergebnis |
| --- | --- |
| ZephPacket-Host | Release 7/7 CTest mit `-Werror`, separat 7/7 mit ASan/UBSan und `-Werror`. Bibliotheksbuild ohne Tests bestanden. Keine CTest-Überspringungen. LeakSanitizer deaktiviert. |
| Zephyr-Simulator | 18/18 je Lauf. MeshCore-only und Dual, jeweils einmal regulär und einmal mit ASan/UBSan. Beide Profile wurden mit und ohne Ring geprüft. Keine Überspringungen. Die synthetische Matrix deckt Treiberfehler, vorzeitige, doppelte und späte IRQs, Timeout ohne IRQ und Ringüberlauf ab. |
| MeshCore-Regression | 268/268 originale ZInkCore-Hostfälle und 47/47 Manifeste. 12/12 gespeicherte 0A-Image-Hashes. Erweiterter RX-Replay mit 270/270 Fällen und bytegleicher, einmaliger Übergabe über den gepinnten Dispatcher. |
| Companion-Builds | Alle acht Profile je mit und ohne Ring gebaut. Kontaktlimits und aufgelöste App-Kconfig-Werte geprüft. Linker-, Bildgrößen und SHA-256 abgelegt. [Ressourcen](docs/RESOURCE_BUDGET.md#spi-dio-kandidat-gegen-die-passive-referenz) |
| Gerätegrenze | Standby ist auf der Softwareseite über Chipmodus und DIO-Low belegt. Physische Funkruhe, Zeitgrenzen unter Last und die RX-/CAD-Geräteabnahme bleiben offen. Die generische asynchrone CAD-API ist in diesem Kandidaten deaktiviert. Die Companion-Kalibrierprobe nutzt den synchronen Pfad. |

[Prüfbefehle, Revisionen und Toolchain](docs/TEST_STRATEGY.md#native-spi-dio-kandidaten-reproduzieren)

## Phase 2 – Nachprüfung der passiven MeshCore-RX-Integration

Historischer Prüfstand vor Freigabe und Zusammenführung des Offline-Adapters.

Die unabhängige Review zu `f71cfa0950cd61883e2b7c0e63fb6513820384af` stellte die passive Etappe wegen eines P2 zurück. Der generische MeshCore-CONTROL-Frame `2e 00 a0 01` wurde vor dem Dispatcher verworfen. Die unabhängige Nachprüfung hat die Korrektur auf `ab8f42d` freigegeben. Die physische LoRa-TX-Sperre bleibt geschlossen. [Ursache und Wiregrenze](docs/adr/0007-phase2-meshcore-rx.md)

| Prüfung | Ergebnis |
| --- | --- |
| MeshCore-Baseline und RX-Replay | 268/268 originale ZInkCore-Hostfälle, 47/47 Manifeste und 12/12 gespeicherte 0A-Image-Hashes. Zusätzlich 270/270 Fälle im erweiterten Hostlauf. Der unmodifizierte Dispatcher und Mesh-Kern erhielten je Replay 289 MeshCore-Frames bytegleich und genau einmal. Die geprüften CONTROL- und RAW-Callback-Payloads stimmen überein. |
| ZephPacket-Host | 6/6 CTest in Release sowie 6/6 mit ASan/UBSan. Kein CTest übersprungen. LeakSanitizer deaktiviert. Separater Bibliotheksbuild bestanden. 33 MeshCore-TX-Vektoren stimmen im Hostmodell in Bytes und Zeitpunkten überein. |
| Zephyr-Simulator | 6/6 je Profil ohne Überspringung. Das unveränderte IRQ-/Stopp-Testset und der erweiterte RX-Übergabetest liefen auf `native_sim/native/64`. |
| Companion-Targets | Acht Pristine-Builds für Heltec V3 BLE und Wi-Fi, M1 und T1000-E, jeweils MeshCore-only und Dual. Statische Ressourcen und Transport-/Kontaktvergleich siehe [Ressourcenbudget](docs/RESOURCE_BUDGET.md#meshcore-rx-nachprüfung). |
| Offline-Adapter | Separater Worktree auf `codex/phase2-active-adapters`, Startcommit `d2038b5`. SX1262- und LR1110-IRQ-Wortauswertung besteht 22 synthetische Prüffälle im Hosttest mit ASan/UBSan. SPI/DIO-Anbindung, aktive Geräteintegration und Qualifikation stehen aus. Historischer Stand vor der Freigabe der passiven Korrektur. |

Linux x86_64 mit GCC 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1 und West 1.5.0. Firmware-Builds mit Zephyr SDK 1.0.1 und Arm-/Xtensa-GCC 14.3.0 im isolierten West-Arbeitsbereich auf ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Die Geräte-, HF- und Anwenderabnahme bleibt offen. [Reproduktion](docs/TEST_STRATEGY.md#nachprüfung-der-meshcore-rx-kompatibilität)

## Phase 2 – Isolierter Zephyr-Reviewstand

Historischer Build- und Teststand zu `f71cfa0` vor der P2-Korrektur.

`codex/phase2-zephyr-integration` enthält den Offline-Kandidaten auf dem ZInkCore-Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Der freigegebene Kern ist unverändert. Reguläre MeshCore-Sendewünsche und `cad.ceiling` erreichen dieselbe gesperrte Admission. Die gepatchten nativen Treibereinstiege sperren synchronen und asynchronen LoRa-TX sowie Testträger. Das RX-Profil, die Empfangsmetadaten und der bestehende MeshCore-Pfad werden für strukturell eindeutige MeshCore-Pakete weiterverwendet. Dual zählt AX.25-Eingänge lokal. [ADR 0006](docs/adr/0006-phase2-offline-kandidaten.md)

| Ebene | Offline-Ergebnis |
| --- | --- |
| ZephPacket-Host | Release 6/6 CTest, ASan/UBSan 6/6 CTest, keine CTest-Überspringungen. LeakSanitizer deaktiviert. Separater Bibliotheksbuild bestanden. 23 gültige MeshCore-TX-Vektoren sind im Hostmodell byte- und zeitgleich. |
| Zephyr-Kandidaten | Acht Companion-Builds für Heltec V3 BLE und Wi-Fi, M1 und T1000-E, jeweils MeshCore-only und Dual. Baseline-Transport und Kontaktlimits erhalten. [Ressourcen](docs/RESOURCE_BUDGET.md#isolierte-zephyr-kandidaten-phase-2) |
| Simulierter Adapter | Beide Profile 6/6 auf `native_sim/native/64`, ohne Überspringung. IRQ auf der Frist, fehlender/später IRQ, Befundübernahme bei fehlgeschlagener Funkruhe, altes Token, negativer Startbeleg vor Trigger und RX-Korpus geprüft. |
| MeshCore-Baseline | 268/268 ZInkCore-Hosttests, 47/47 Manifeste und 12/12 gespeicherte Baseline-Image-Hashes. Aktive TX-Zeitplanung und die `cad.ceiling`-Semantik unter HF sind offen. |
| Geräte | Die Kandidaten wurden nicht geflasht. Physischer Start, Ende, Ruhe, CAD-Grenzen, chipgebundene Capture-Synchronisation, exklusive physische Konfigurationshoheit und Executor-Latenz auf den drei Zielgeräten bleiben offen. [Abnahmevorschlag](docs/TEST_STRATEGY.md#hardwareabnahme-nach-dem-isolierten-review) |

[Reproduktion und Prüfbefehle](docs/TEST_STRATEGY.md#offline-kandidaten-reproduzieren) · [Architektur](docs/ARCHITECTURE.md#isolierte-zephyr-kandidaten)

## Phase 2 – Synchronisierter TX-Stopp

Die dritte unabhängige Review zu `564fc4c4386284f1e46becda3a94684de5dac421` bestätigte die Behebung des CAD-P2 und den präzisierten P3-Vertrag im Hostmodell. Die Nacharbeit auf `codex/phase2-radio-review` ersetzt beim erzwungenen Stopp eines aktiven TX das getrennte Abholen und Stoppen durch `stop_and_resolve`. Gültige TX-Befunde bis zum synchronisierten Tokenabschluss und bestätigte Funkruhe sind zwei Befunde derselben Operation. Die ursprüngliche IRQ-Frist und gültige physische Endzeiten für AX.25-T1 bleiben erhalten. [API](include/zephpacket/radio.h) · [Architektur](docs/ARCHITECTURE.md#hardwareunabhängiger-stand-in-phase-2)

| Prüfung | Ergebnis |
| --- | --- |
| Review-Reproduktionen | TX_DONE bei 1008 µs nach dem Executor-Sample bei 1007 µs ergibt sowohl bei Disconnect als auch bei Reset `SENT` mit Endzeit 1008 µs und 8 µs Buchung. TX_NO_RF bei 1001 µs zwischen Dispatch bei 1000 µs und unsicherer Startrückgabe ergibt `NOT_SENT` mit 0 µs Buchung. |
| Ereignisreihenfolgen | 80 Kombinationen decken fünf Stoppgründe, Übernahme am Eintritt, Erfassung während des Stopps, Übernahme beim Abschluss, fehlenden Befund, TX_DONE/TX_NO_RF und fehlgeschlagene Funkruhe ab. Eine Meldung nach Tokenabschluss liefert kein zweites Ergebnis und kann keinen späteren Befund überschreiben. Ungeklärte Fälle ergeben `UNKNOWN` mit voller Reservierung. Alte Zeitdomänen liefern keinen T1-Bezug. |
| Host und MeshCore | Release und ASan/UBSan jeweils 6/6 CTest, keine CTest-Überspringungen. LeakSanitizer deaktiviert. Separater Bibliotheksbuild bestanden. 23 MeshCore-TX-Vektoren sind byte- und zeitgleich. Auf dem ZInkCore-Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` 268/268 Hosttests, 47/47 Manifeste und 12/12 gespeicherte Image-Hashes. |
| Unabhängige Airtime-Rechnung | Seed `0x2ad15eed`, 934 Annahmen mit je einem Terminalergebnis. Vor Schluss-Reset 72 gesendet, 57 unklar und 801 sicher ausgeblieben. Über 129 RF-Intervalle ergeben sich maximal 95/100 µs und 130/130 µs Fensterbelegung. Die separate lineare Buchungshistorie bestätigt die Admission bei jedem Start. Die maximale Wartezeit im freien Kanal beträgt 22 µs bei einer Testgrenze von 65 µs. |
| Adapter-Machbarkeit | Die dokumentierten SPI-, IRQ- und Standby-Bausteine beider Chips tragen den Entwurf. Die Race-Grenze zwischen Funkende und Standby, PA-Abregelung, ursprünglicher Zeitstempel und Verhalten bei Chip-/SPI-Fehlern erfordern Geräte-Traces. Zephyr-Integration, Geräte-, HF- und Anwenderabnahme stehen aus. [SX1262 und LR1110](docs/TEST_STRATEGY.md#tx-stopp-auf-sx1262-und-lr1110) |

Geprüft auf Linux x86_64 mit GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1 und Python 3.13.5. Die zusätzliche Callback-Adresse erhöht die Managergröße gegenüber `564fc4c` hier von 4.672 auf 4.680 B.

```bash
cmake -S . -B /tmp/zephpacket-stop-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-stop-release
ctest --test-dir /tmp/zephpacket-stop-release -V
cmake -S . -B /tmp/zephpacket-stop-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-stop-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-stop-asan --output-on-failure
cmake -S . -B /tmp/zephpacket-stop-library -G Ninja -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-stop-library
```

Für die Baseline wurde der oben genannte ZInkCore-Pin per `git archive` isoliert. Dort liefen `python3 zephcore/scripts/board_manifest.py check` und `python3 tests/run.py run`. Im bestehenden isolierten 0A-Buildverzeichnis wurden `sha256sum -c` für die [0A-Prüfsummen](docs/baseline/zinkcore-artifacts.sha256) und die [Heltec-Transport-Prüfsummen](docs/baseline/heltec-v3/artifacts.sha256) ausgeführt.

## Phase 2 – Zweite Review-Nacharbeit

Ausgangspunkt ist der unabhängig nachgeprüfte Commit `8782a56adef4bdbe010047b96f930d30f5434ed3`. Die Nachprüfung bestätigte die Behebung der physischen TX-Startfrist und die konservative Airtime-Abrechnung. Die folgenden Änderungen liegen auf `codex/phase2-radio-review`. [Treibervertrag](include/zephpacket/radio.h) · [Dauerhafte Regressionen](tests/radio/test_radio.c)

| Prüfbereich | Ergebnis im Hostmodell |
| --- | --- |
| Aktiver TX, gleiche Zeitbasis | Die Matrix prüft 48 Kombinationen aus sechs Auslösern und acht Befunden. Erfasste, gültige Datensätze gewinnen vor Timeout, Disconnect und Reset. Der Profilwechsel bleibt bei aktivem TX abgewiesen. Fehlgeschlagene Funkruhe beim Reset erhält ein bereits bestätigtes TX-Ergebnis und sperrt weitere Starts. Unsicherer Start mit bereits erfasstem Negativbeleg endet ohne Airtime-Buchung. |
| Aktiver TX, Zeitdomänenwechsel | Uhrenrücksprung über den Executor, rückwärts datierter Reset und expliziter Reset mit numerisch höherer Zeit geprüft. Ein noch aktiver TX endet unklar mit voller Reservierung. Bereits feststehende Ergebnisse behalten Status und Kosten, ihr T1-Bezugspunkt verfällt. Die Wiederaufnahme wartet ein volles Beobachtungsfenster ab Funkruhe. |
| CAD-Auswahl unter Budgetdruck | Fristen auf der Summe aus CAD-Mindestdauer und Startlatenz scheiden aus. Bei verfügbarer CAD-Obergrenze scheidet auch deren exklusive Gleichheitsgrenze aus. Beide Protokollrollen erhalten den ersten ausreichenden Tick, höchstens eine zusätzliche Chance und anschließend den zuvor budgetblockierten langen Auftrag. |
| Inklusive IRQ-Grenze | Timer zuerst auf der Grenze, rechtzeitig erfasster IRQ auf dem letzten Tick, später IRQ und fehlender IRQ geprüft. Ein Post-Grenz-Poll am Folgetick entscheidet ohne weitere IRQ-Benachrichtigung. Bei fehlendem darstellbarem Folgetick unterbleibt der TX-Start. Der reale Zephyr-Weckpfad bleibt ein verpflichtender Integrationsnachweis. [Prüfkriterien](docs/TEST_STRATEGY.md#irq-weckpfad-in-zephyr) |

Auf Linux x86_64 mit GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1 und Python 3.13.5 bestanden Release und separater ASan/UBSan-Build jeweils **6/6 CTest** einschließlich Codec, Klassifikation, Golden-Vektoren und deterministischem RX-Fuzzing. LeakSanitizer war deaktiviert. Der Bibliotheksbuild mit `BUILD_TESTING=OFF` bestand separat. Die 23 MeshCore-TX-Vektoren blieben byte- und zeitgleich. Der Mischlasttest mit Seed `0x2ad15eed` ergab **934 Annahmen mit je einem Terminalergebnis**, davon vor dem Schluss-Reset 72 gesendet, 57 unklar und 801 sicher ausgeblieben. Die unabhängige Rechnung über 129 RF-Intervalle ergab **95/100 µs** und **130/130 µs** maximale Belegung. Die separate lineare Buchungshistorie bestätigte die Admission bei jedem Start. Die maximale Wartezeit im freien Kanal betrug 22 µs bei einer Grenze von 65 µs.

Die Baseline-Regression auf dem archivierten ZInkCore-Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` ergab erneut **268/268 Hosttests**, **47/47 Manifeste** und **12/12 gespeicherte Image-Hashes**. Die Objektmessung für x86_64, Cortex-M4 und ESP32-S3 ergab jeweils 8 B zusätzlichen Speicher pro Manager. [Messwerte und Befehle](docs/RESOURCE_BUDGET.md#radio-manager-phase-2)

```bash
cmake -S . -B /tmp/zephpacket-followup-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-followup-release
ctest --test-dir /tmp/zephpacket-followup-release -V
cmake -S . -B /tmp/zephpacket-followup-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-followup-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-followup-asan --output-on-failure
cmake -S . -B /tmp/zephpacket-followup-library -G Ninja -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-followup-library
```

Für ZInkCore den Pin per `git archive` isolieren, dort `python3 zephcore/scripts/board_manifest.py check` und `python3 tests/run.py run` ausführen und im isolierten 0A-Buildverzeichnis beide [Hashlisten](docs/baseline/README.md#heltec-v3-transport-baselines) mit `sha256sum -c` prüfen. Der Umfang dieser Nacharbeit war Host-, Objekt- und Offline-Baseline-Abnahme. Zephyr-Integration, Kandidaten-Firmware, Geräte-, HF- und Anwenderabnahme wurden in dieser Etappe nicht ausgeführt.

## Phase 2 – Review-Nacharbeit

Ausgangspunkt der unabhängigen Review war `b92f538ca8e70b361afee1e6ec8f69c56ebcb24f`. Die vorigen Hosttestergebnisse wurden unabhängig reproduziert. Die folgende Nacharbeit liegt zur erneuten Review vor. [Treibervertrag](include/zephpacket/radio.h) · [Testfälle](tests/radio/test_radio.c)

| Befund | Änderung und Prüfung |
| --- | --- |
| P1 Physische TX-Deadline | `begin_tx` erhält Dispatch und exklusive absolute Startfrist. Obergrenzen für den Start einschließlich Treiber-/Chip-Latenz und eine erneute Prüfung am Auslöser verhindern physische Starts ab der Frist. Tests trennen Aufruf und RF-Start und prüfen eine Mikrosekunde davor, genau auf der Frist und eine Mikrosekunde danach. |
| P2 Verzögerte Verarbeitung | `take_tx_event` liefert die synchronisierte Erfassung unabhängig von der Executor-Benachrichtigung. Ein rechtzeitig erfasstes TX_DONE gewinnt auch bei verspäteter Timerverarbeitung und liefert das ursprüngliche physische TX-Ende für T1. Zu spät erfasste und fehlende Abschlüsse bleiben unklar und kosten die volle Reservierung. Doppelte und alte Meldungen erzeugen kein zweites Ergebnis. |
| P2 Kontrollframes unter Budgetdruck | Ein ausgewählter blockierter Datenauftrag lässt nach zwei normalen Budget-Überholungen einen weiteren CAD-Versuch für einen passenden Kontrollframe mit erreichbarer Frist zu. Der Test tauscht die Protokolle und prüft das gemeinsame Limit, die Fristreihenfolge und die anschließende Bedienung des langen Datenauftrags. Weitere Fristen können zugunsten des Datenauftrags verstreichen. |
| P3 Konfigurationsfehler | Fehlerinjektion bei Init, Profilwechsel mit Teilkonfiguration und Reset mit wartendem und aktivem TX. Wartende Aufträge melden beim fehlgeschlagenen Wechsel Treiberfehler. Ein erfolgloser Reset lässt TX gesperrt. Wiederherstellung setzt das letzte bestätigte Profil und wartet ein volles Beobachtungsfenster ab neuer bestätigter Funkruhe. |

Auf Linux x86_64 mit GCC 14.2.0 bestanden Release und separater ASan/UBSan-Build jeweils **6/6 CTest**. LeakSanitizer war deaktiviert. Der Bibliotheksbuild mit `BUILD_TESTING=OFF` bestand separat. Alle 23 gültigen MeshCore-Vektoren blieben im Vergleich byte- und zeitgleich. Der Mischlasttest mit Seed `0x2ad15eed` ergab 934 Annahmen mit je genau einem Ergebnis. Die unabhängige Intervallrechnung über 129 Funkintervalle ergab 95/100 und 130/130 µs maximale Belegung der Testfenster. Der freie Kanal blieb mit maximal 22 µs unter der Testgrenze von 65 µs. Die ZInkCore-Baseline-Regression ergab erneut 268/268 Hosttests, 47/47 Manifeste und 12/12 gespeicherte Image-Hashes. [Ressourcenbedarf und Messbefehle](docs/RESOURCE_BUDGET.md#radio-manager-phase-2)

Die drei Host-Builds wurden mit den folgenden Befehlen eingerichtet. Die ZInkCore-Baseline wurde wie im anschließenden Abschnitt beschrieben geprüft.

```bash
cmake -S . -B /tmp/zephpacket-review-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-review-release
ctest --test-dir /tmp/zephpacket-review-release -V
cmake -S . -B /tmp/zephpacket-review-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-review-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-review-asan --output-on-failure
cmake -S . -B /tmp/zephpacket-review-library -G Ninja -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-review-library
```

Diese Etappe enthält ausschließlich Host-, Objekt- und Offline-Baseline-Nachweise. Die Zephyr-Integration, Geräte- und Funkprüfung stehen aus. Die Arbeits- und Prüfschritte waren auf ZephPacket und temporäre Verzeichnisse begrenzt.

## Phase 2 – Hardwareunabhängiger Radio Manager vor Review

Prüfstand ist der ZephPacket-Arbeitsbaum auf Basis `7a87d5825a45f75b590d715f119b196f265c8c2c` mit den Phase-2-Änderungen. `zephpacket_radio` ist eine separate heapfreie C99-Bibliothek. Verwaltungsframes verwenden dieselbe Zulassung wie Daten- und Kontrollframes. Terminalergebnisse unterscheiden bestätigtes TX mit tatsächlichem Sendeschluss, sicher ausgebliebenes TX und unklaren Ausgang. [API](include/zephpacket/radio.h) · [Architektur](docs/ARCHITECTURE.md#hardwareunabhängiger-stand-in-phase-2)

| Prüfung | Ergebnis |
| --- | --- |
| Host, Linux x86_64, GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1, Python 3.13.5 | Release 6/6 CTest, separater Debug-Build mit ASan/UBSan 6/6. LeakSanitizer war deaktiviert. Separater Bibliotheksbuild mit `BUILD_TESTING=OFF` bestanden. Bestehende Codec-, 256-Startbyte-, MeshCore-Korpus- und Fuzz-Prüfungen liefen mit. |
| Besitz, Rückstau und Fehler | Zweiter Chip-Claim abgewiesen. Vier TX-Plätze pro Protokoll, je einer für Kontrolle reserviert. RX-Busy, wiederholtes CAD-busy, CAD-Fehler, CAD-Deadline, TX-Timeout, Abbruch, verloren gegangener und doppelter Callback, Uhr-Rücksprung sowie verspäteter Callback nach Reset geprüft. Fehlende Funkruhe und widersprüchliche TX-Messung sperren weitere Starts. |
| MeshCore-Regression | Alle 23 strukturell gültigen Frames des synthetischen Korpus `v1b.1` in MeshCore-only und Dual ohne AX.25-Last mit identischen TX-Bytes, Längen und virtuellen Zeitpunkten. Separat auf dem archivierten ZInkCore-Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` 268/268 Hosttests und 47/47 Boardmanifeste. Die gespeicherten acht 0A- und vier Heltec-Transport-Hashes stimmen. |
| Fairness im freien Kanal | Vier dauerhaft verfügbare Ströme über beide Protokolle und Klassen, unterschiedlich lange Frames und konservative Reservierungen. Über 200 Starts maximal 22 µs virtuelle Wartezeit zwischen Starts je Strom bei einer Testgrenze von 65 µs. Die Airtime-Differenz bleibt je Klasse innerhalb der längsten gemessenen Framezeit in dieser Klasse. Budget-Überholen gesondert geprüft. |
| Airtime und Ergebnisse unter Mischlast | Seed `0x2ad15eed`, 6.500 virtuelle Schritte und 937 Annahmen mit je genau einem Ergebnis, einschließlich Schluss-Reset. Vor dem Schluss-Reset 71 bestätigt gesendet, 58 unklar und 804 sicher ausgeblieben. Der unabhängige Prüfer wertete 129 aufgezeichnete Intervalle aus. Maximale Fensterbelegung 95/100 µs in Band 0 und 130/130 µs in Band 1. Ein zweiter Test prüft konservative Reservierungen aus einer separaten Abschlusshistorie. |
| Ressourcen | Statischer Speicher je Manager 4.648 B auf x86_64, 4.488 B für Cortex-M4 und 4.616 B für ESP32-S3. Keine Heap-Allokation. Code- und Stackwerte siehe [Ressourcenbudget](docs/RESOURCE_BUDGET.md#radio-manager-phase-2). |

Reproduktion ab ZephPacket-Repository-Wurzel.

```bash
cmake -S . -B /tmp/zephpacket-phase2-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-phase2-release
ctest --test-dir /tmp/zephpacket-phase2-release -V
cmake -S . -B /tmp/zephpacket-phase2-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-phase2-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-phase2-asan --output-on-failure
cmake -S . -B /tmp/zephpacket-phase2-library -G Ninja -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-phase2-library
```

Zur Baseline-Regression den angegebenen ZInkCore-Pin per `git archive` in ein separates temporäres Verzeichnis entpacken und dort `python3 zephcore/scripts/board_manifest.py check` und `python3 tests/run.py run` ausführen. Im bestehenden isolierten Baseline-Buildverzeichnis `sha256sum -c` jeweils mit [0A-Prüfsummen](docs/baseline/zinkcore-artifacts.sha256) und [Heltec-Transport-Prüfsummen](docs/baseline/heltec-v3/artifacts.sha256) aufrufen.

### Offene Integrationsentscheidungen

Am ZInkCore-Pin ruft `zephcore/src/Dispatcher.cpp:618` reguläres TX und den konfigurierbaren `cad.ceiling`-Pfad auf. Der Vorgabewert von 15 s steht in `zephcore/helpers/NodePrefs.h:99`. `zephcore/app/KissModem.cpp:479` ist ein weiterer direkter Aufrufer. `LoRaRadio::txWaitThreadFn` veröffentlicht im Baseline-Pfad den Erfolg vor der RX-Reaktivierung. Der Adapter braucht daher einen nachvollziehbaren IRQ-Endzeitstempel und einen getrennten Ready-Nachweis. `cad.ceiling`, Chip-Timeouts, IRQ-/Reset-Kanten, konfigurierte Bandzuordnung und das Weiterreichen von MeshCore-Logging und Statistiken sind vor dem integrierten Nachweis zu entscheiden. [ADR 0002](docs/adr/0002-gemeinsamer-radio-manager.md)

Die Hosttests belegen MeshCore-TX-Transparenz im Manager. Die Gleichheit des integrierten MeshCore-only-Verhaltens einschließlich konfiguriertem CAD, Companion und Repeater bleibt zu prüfen. Zephyr-Adapter, Live-RX, SX1262-/LR1110-Kandidaten-Smokes, Firmware-Linkerwerte, Stack-Hochwasserstände, Geräte-, Client- und HF-Abnahme stehen aus. Über einen vollständigen Stromverlust gehen flüchtige Aufträge und Ergebnisse verloren. Das Airtime-Konto wird in diesem Fall durch ein volles Beobachtungsfenster Funkruhe konservativ abgesichert. Ein persistentes Journal bleibt eine Option für schnellere Wiederaufnahme. In dieser Etappe gab es keine Funkübertragungen oder Änderungen in produktiven Firmware-Repositories.

## Arbeitspaket 1B

Der C99-Klassifikator prüft die PHY-Freigabe, die Protokollkandidaten und die Wirestruktur. Er liefert ein Ergebnis mit Diagnosecode. Ablehnung, unbekannter Kandidat oder Mehrdeutigkeit liefern keinen Protokollselektor. Die Bibliothek hat keine Dispatch-, Radio- oder TX-Schnittstelle. Für MeshCore endet die Prüfung an der sichtbaren Wirestruktur. Authentifizierung, Entschlüsselung, Routing und Sitzungszustand gehören in die spätere Integration. [API](include/zephpacket/classify.h) · [Wireprofil](docs/PROTOCOLS.md#passive-klassifikation-in-1b)

| Prüfung | Ergebnis |
| --- | --- |
| Linux x86_64, GCC 14.2.0, C99 Release mit `-Werror` | 5/5 CTest. 256 erste Bytes ergeben 36 AX.25-Präfixe, 64 MeshCore-Präfixe, 156 unbekannte und keine Überschneidung. Die 12 gültigen AX.25-Vektoren und das synthetische MeshCore-Korpus `v1b.1` mit 49 Vektoren prüfen Sollklassen, Typen, Routen, Größen und Diagnosecodes. |
| Beschädigte und abgeschnittene Frames | 3.736 AX.25- und 6.768 MeshCore-Einzelbitmutationen. Bei negativer PHY-Integrität immer Verwerfung. Die AX.25-Mutationen der Referenzframes scheitern auch ohne PHY-Fehler am FCS bzw. an der Klassifikation. Abgeschnittene Referenzframes, Überlängen und gültige AX.25-FCS bei unzulässigen Adressen oder Controls werden geprüft. |
| FCS-Überschneidung | Ein zufälliger und ein gezielt erzeugter AX.25-FCS-Treffer bleiben bei strukturell gültigem MeshCore-Payload MeshCore. Ein unbekannter MeshCore-Typ mit passender FCS bleibt verworfen. |
| Deterministisches Fuzzing und Sanitizer | 300.000 Eingaben je Lauf mit Seeds `0x1b25a5f1`, `0x83a281f3`, `0xc974013d`. Zufallsdaten von 0 bis 512 B, Trunkierungen, variierte Vektoren mit und ohne neu berechnete FCS und AX.25-Decode/Encode-Rundlauf. Separater Debug-Build mit ASan/UBSan 5/5. LeakSanitizer war deaktiviert. Der Bibliotheksbuild mit `-DBUILD_TESTING=OFF` bestand separat ohne Python. |
| ZInkCore-Regression am Baseline-Pin | `python3 zephcore/scripts/board_manifest.py check` 47 Manifeste, 0 Fehler. `python3 tests/run.py run` 268/268, einschließlich Dispatcher-Tests. Die Prüfsummen aller acht 0A-Imageartefakte stimmen. |
| Ressourcenmessung | ESP32-S3-Objekt zusätzlich zum Codec 628 B Code, Literale und Konstanten. Statischer Klassifikator-Stackframe 128 B. Linux-Hostbenchmark von 6,6–8,3 ns für Abweisung und MeshCore bis 2,23 µs für den 255-B-AX.25-Frame. [Messwerte und Grenzen](docs/RESOURCE_BUDGET.md#klassifikator-1b) |

Prüfstand ist ZephPacket-Arbeitsbaum auf Basis `b255d03` mit 1B-Änderungen. Die folgenden Befehle reproduzieren die Hosttests ab Repository-Wurzel.

```bash
cmake -S . -B /tmp/zephpacket-1b-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-1b-release
ctest --test-dir /tmp/zephpacket-1b-release -V
cmake -S . -B /tmp/zephpacket-1b-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-1b-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-1b-asan --output-on-failure
```

Die aktuelle Präfixmatrix macht Mehrdeutigkeit mit dem gepinnten Profil unerreichbar. Sie ersetzt bei einer neuen Profilversion keine erneute Prüfung. Fehlende PHY-Integrität sperrt beide Protokolle auch dann, wenn Bytes zufällig die Syntax einer Klasse erfüllen. Firmware-Einbindung, Stack-Hochwasserstände, Gerätelaufzeit, HF und Anwenderabnahme wurden in 1B nicht geprüft.

## Heltec V3 mit getrennten Transporten

Zwei isolierte ZInkCore-Sysbuilds bestätigen bei je **120 Kontakten** gegenüber dem kombinierten 0A-Image die Einsparungen **87.368 B DRAM und 372.464 B Flash** für BLE und **46.808 B DRAM und 147.152 B Flash** für Wi-Fi. Bei BLE entfallen 28.672 B der DRAM-Differenz auf den kleineren System-Heap. Beim Wi-Fi-Profil aktiviert der gepinnte Stand durch Abschalten von Bluetooth seinen UART-Companion. Die ausgewiesene Einsparung enthält dessen Kosten. [Vergleich und Linker-Nachweis](docs/RESOURCE_BUDGET.md#heltec-v3-transport-baselines) · [Buildbefehle und Artefakte](docs/baseline/README.md#heltec-v3-transport-baselines)

## Arbeitspaket 1A

Die C99-Bibliothek kodiert und dekodiert vollständige AX.25-LoRa-Frames mit FCS. Sie erkennt die aktive Modulo-8-Teilmenge, prüft Rufzeichen, SSID-Bits, Endbit, Via-Grenze, Control und PID und liefert typisierte Fehler. Der Decoder referenziert die Info-Bytes im originalen Puffer. Der Encoder kann diese Bytes im selben Puffer erneut kodieren. API und Implementierung sind Zephyr-, Hardware- und Transport-unabhängig und benötigen keinen Heap. MIT und die Herkunft der eigenen Spezifikationsableitungen und synthetischen Testdaten sind dokumentiert. [API](include/zephpacket/ax25.h) · [Profil](docs/PROTOCOLS.md#codec-api-in-1a) · [Herkunft](docs/LICENSING.md#herkunft-des-codecs-und-der-vektoren-aus-1a)

| Prüfung | Ergebnis |
| --- | --- |
| Linux x86_64, GCC 14.2.0, C99 Release, `-Werror` | 2/2 CTest-Tests. Der Codec-Test enthält 12 gültige und 19 ungültige Golden-Frames, alle 36 Zielzeichen, alle 128 I-Control-Kombinationen sowie FCS-Bitfehler, Puffergrenzen und überlappende Info-Bytes. Der zweite Test vergleicht die Golden-Datei bytegenau mit dem unabhängigen Python-Generator. |
| Linux x86_64, GCC 14.2.0, Debug, ASan/UBSan | 2/2 CTest-Tests bei `detect_leaks=0`. LeakSanitizer brach mit aktivierter Leckprüfung wegen der ptrace-Umgebung ab. Adress- und Undefined-Behavior-Prüfungen waren aktiv. |
| Isolierter C99-Objektbuild `-Os -fstack-usage` | x86_64: 1.436 B `.text`, 72 B `.rodata`, 0 B `.data/.bss`. Cortex-M4/Thumb mit GCC 14.3.0: 1.080 B `.text`, 18 B `.rodata`, 0 B `.data/.bss`. Die einzigen undefinierten Symbole im ARM-Objekt sind Standard-C-Speicherfunktionen. |
| Speichervertrag | `sizeof(ax25_frame)=104 B` auf x86_64. GCC meldet für Decode/Encode im Einzelobjekt statische Stack-Frames von 176/80 B auf x86_64 und 144/40 B auf Cortex-M4. Dazu kommen Aufruferpuffer und die Stackkosten aufgerufener Funktionen. Das sind keine Firmware-Linkerwerte oder Stack-Hochwasserstände. |

Reproduktion mit `cmake -S . -B /tmp/zephpacket-host -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror`, dann `cmake --build /tmp/zephpacket-host` und `ctest --test-dir /tmp/zephpacket-host --output-on-failure`. Für Sanitizer ein separates Verzeichnis mit `-DZEPHPACKET_SANITIZERS=ON -DCMAKE_BUILD_TYPE=Debug` konfigurieren und `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1` für CTest setzen, wenn LeakSanitizer unter dem Runner nicht verfügbar ist.

## Baseline 0A

Gepinnt sind ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Die App stammt aus einem Git-Archiv des Pins, die geklonten Module aus sauberen Revisionen und der Patchsatz aus ZInkCore. ZInkCore-Hostsuite `python3 tests/run.py run` **268/268**, Boardmanifest **47/47**. Alle sechs App-Builds für Heltec V3, ThinkNode M1 und T1000-E als Companion und Repeater bestanden. Die Buildbefehle, Linkerwerte, Image-Hashes und aufgelöste West-Liste liegen im [Baseline-Verzeichnis](docs/baseline/README.md). Der Heltec-V3-Companion mit den bisherigen BLE-/Wi-Fi-Defaults belegt laut Linker 379.808 von 380.672 B DRAM bei 120 MeshCore-Kontakten. Die Differenz von 864 B ist keine Laufzeitreserve und stützt die Priorisierung getrennter Builds. M1 und T1000-E behalten in der Baseline je 350 Companion-Kontakte.

Der reine Bibliotheksbuild mit `-DBUILD_TESTING=OFF` bestand separat ohne Python-Suche. Die Hosttests des Codecs und die Firmware-Baseline sind getrennte Nachweise. Die ZInkCore-Referenzen enthalten den neuen AX.25-Codec nicht. Es gab keine Funkübertragungen oder Änderungen in produktiven Firmware-Repositories.

## Überführung der Evaluierung

Die drei Dateien unter [Evaluierung](Evaluierung/README.md) bleiben als Forschungsergebnis erhalten. Die folgende Tabelle bestimmt, wie ihre Aussagen für ZephPacket weiterverwendet werden.

| Befund oder Ansatz der Evaluierung | Gültigkeit für die Projektplanung |
| --- | --- |
| Gültiges AX.25-Zielpräfix und akzeptierte MeshCore-Versionsbits sind an den gepinnten Ständen disjunkt. 36 alphanumerische Startzeichen wurden offline geprüft. | Gültig für die untersuchten Versionen und das definierte AX.25-Profil. Der strikte Dispatcher prüft den vollständigen Frame. MeshCore-Versionen erhalten eine Regression pro Upgrade. |
| AXLoRaTNC kann FCS-gültige Rohbytes trotz nicht erfolgreicher AX.25-Dekodierung an KISS ausliefern. | Gültiger Legacy-Befund. Die Gegenrichtung bleibt separat zu testen. Eine neue ZephPacket-Validierung korrigiert das Verhalten externer Geräte nicht. |
| Stock-Profile unterscheiden sich. Kurze AX-Präambel und RX-Duty-Cycle, CAD und SRD-Budget sind gesondert zu prüfen. | Gültig. Aus der beobachteten OpenWebRX-Anzeige folgt ein Empfangshinweis. Installiertes Decoder-Binary, genaue Ursache des Labels und produktiver Mischbetrieb bleiben offen. |
| Bestehende CAD-Korrekturen und Radio-Abstraktion eignen sich zur Wiederverwendung. | Gültig. SX1262 und LR1110 einzeln qualifizieren. Das absolute Budget liegt künftig unterhalb aller Sender. |
| AXLoRaTNC-Codec, L2, Hostmode und Digi nach Lizenzklärung übernehmen. | Durch eigenständige Implementierung abgelöst. Die Lizenzklärung für eine AXLoRaTNC-Codeübernahme ist aus dem kritischen Pfad entfernt. |
| AXLoRaTNC-Ded-Native-Tests brachen beim fehlenden `d_upath` ab. | Dokumentiertes Verhalten der Referenz. Für ZephPacket ein Anlass für einen neuen Persistenztest auf Basis der eigenen Hostmode-Konfiguration. |
| Firmware-Mailbox und Übernahme eingebauter Anwendungsdienste wurden als spätere Möglichkeiten betrachtet. | Firmware-BBS ist ausgeschlossen. Externe Dienste werden über KISS/WA8DED angebunden. NET/ROM ist eine spätere separate Interoperabilitätsfrage. |
| Grobe Machbarkeit und frühere Speicherzahlen. | Historische Ausgangsdaten. Die Budgetgrenzen und die Freigabe brauchen neue Messungen an der festgeschriebenen Kombination aus Board, Rolle und Transport. |

## Offene Entscheidungen und Nachweise

| Thema | Termin und Entscheidungskriterium |
| --- | --- |
| On-Air-Profil und zulässiger Betrieb | Vor HF-Abnahme. Aktive MeshCore-Konfiguration, erlaubtes SRD-/Amateurfunkprofil, belegte Bandbreite, ERP, Präambel und Rückfall auf Dauer-RX messen. |
| MeshCore-Integration und Budgetjournal | Vor produktivem TX den gemeinsamen Pfad im Kandidaten nachweisen. Die konservative Fenster-Neustartsperre ist im Hostkern geprüft. Persistenz für schnellere Wiederaufnahme bleibt optional. |
| AX.25-Legacy-Interop | 1A setzt sechs Via-Felder, beide reservierten Bits und einen bytegetreuen PID-Escape um. Die Funkinteroperabilität mit unveränderten Peers und Unterstützung weiterer Controls bleiben später zu prüfen. |
| Dienste auf einem Board | Primär getrennte Heltec BLE-/Wi-Fi-Builds mit gleichzeitigem Zugriff auf beide Protokolle je Haupttransport. USB-Zuordnung und tatsächliche Ressourcen je Board messen. Die kombinierte Variante ist eine spätere Option ohne verpflichtende Abnahme. |
| XPacket und COM-Bridge | Direkt über USB/Serial qualifizieren. Bridge gesondert nach Clientbedarf, Framing und Latenz bewerten. |
| Intelligentes Routing und NET/ROM | Modell, Nutzen, Overhead und Interoperabilität sind Forschungsfragen der Phase 6. Aktive Routing-/Messframes unterliegen dem gemeinsamen Airtime-Pfad und den Bedingungen des Funkprofils. |
