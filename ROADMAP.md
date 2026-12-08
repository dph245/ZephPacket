# Roadmap

Stand 7. Dezember 2026. Architektur und Phasen sind geplant. Für jeden Abschluss gelten die Nachweise der [Teststrategie](docs/TEST_STRATEGY.md#nachweise-und-grenzen). Die Abnahmekriterien sind Projektziele. Hardware, HF und Anwenderkompatibilität werden erst mit den zugehörigen Prüfungen bestätigt.

## Abhängigkeiten und Reihenfolge

Kritischer Pfad für den ersten Dual-Companion: **0A + 1 → 2 → 3 → 4**. 0A ist die reproduzierte Firmware-Baseline für Phase 2. Die dokumentarische Phase 0 liefert die Grundlagen für Phase 1. Phase 2 kann Radio-Simulation und Airtime-Admission vor Abschluss der Codec-Integration vorbereiten. Der Dual-Repeater beginnt mit UI-Digipeating nach Phase 3. Connected-Digipeating braucht reproduzierbare Connected-Mode-Traces und läuft soweit möglich parallel zu WA8DED/XPacket. Routing-Forschung kann mit Offline-Modellen beginnen. Funk-Routing baut erst auf stabilem Relaybetrieb, Timingmessungen und Tests mit übermäßigen oder ungültigen Routingmeldungen auf.

Die vollständige Plattformqualifikation bleibt Phase 7. Frühe M1-/T1000-E-Smoke-Builds und LR1110-spezifische Prüfungen gehören in Phasen 0A und 2. Der Nachweis der kurzen Präambel und kombinierter Transportspeicherbedarf gehören in Phase 3. Andernfalls würden spätere Hardwarebefunde den Radio Manager oder das Pufferdesign grundlegend ändern. Phase 6 ist keine Abhängigkeit für die Freigabe eines klassischen Dual-Repeaters.

| Parallelisierbarer Strang | Voraussetzung | Liefergegenstand |
| --- | --- | --- |
| 0A Baseline und Plattform-Maps | ZInkCore-/West-Pin, isolierte Buildumgebung | Referenz-Build je Board/Rolle und Budget-Revision |
| Codec und unabhängige Vektoren | Öffentliche Spezifikation und eigener Wirevertrag | Bitgenauer Codec und unabhängige FCS-/Negativtests |
| Radio-Fake und Budgetprüfung | Definierte minimale Ereignisse und Besitzvertrag | Deterministischer Scheduler-/Reset-Test ohne Funkhardware |
| Transport-Harness | Logischer Schnittstellenvertrag | Fragmentierung, Schreibbesitz und Backpressure für USB/BLE/TCP prüfen |
| Client- und COM-Erkundung | Version und erlaubte Testumgebung | XPacket-Referenz, LinBPQ-/LinFBB-Konfiguration und DED-Trace-Anforderungen |
| Routingmodell und passive Daten | Dokumentierte Metrik und klar gekennzeichnete Datengrundlage | Offline-Szenarien und Auswertung ohne zusätzlichen Funkverkehr |

## Phase 0 – Projektgrundlagen

**Status:** 0A freigegeben. Der Heltec-V3-Linkervergleich ergänzt 0A um getrennte BLE- und Wi-Fi-Baselines. Laufzeitgrenzen stehen aus. [Baseline 0A](docs/baseline/README.md)

- **Umfang und Voraussetzung:** Bestehende Evaluierung, technische Ausgangsbasis, eigene Lizenz-/Herkunftsstrategie und nachvollziehbare Trennung zwischen Historie und Entscheidungen.
- **Arbeitspakete:** ADRs, Spezifikationsmatrix, Testplan, vorläufige Ressourcenbudgets. 0A liefert resolved West-Manifest, SDK/Compiler, Kconfig/Overlays, Board-Targets sowie Build- und Testbefunde für die drei primären Boards als Companion und Repeater.
- **Abnahme und Regression:** 0A besteht mit sechs reproduzierbaren Basis-Builds oder mit einzeln erklärten und aufgelösten Baseline-Blockern. Bestehende Host-/Manifest-Suite auf dem Pin ausführen. Linkerberichte und Build-Auflösung ablegen. Phase 1A kann ohne 0A starten.
- **Risiko:** Historische Builds und Kontaktdaten beziehen sich auf teils unterschiedliche Profile. Werte erst nach gepaartem Build als neue Referenz verwenden.

## Phase 1 – AX.25-Codec und passive Klassifikation

**Status:** 1A und 1B freigegeben. Die Firmware-Einbindung folgt in Phase 2. [Nachweise](PROJECT_STATUS.md#arbeitspaket-1b)

- **Umfang und Voraussetzung:** Öffentliche Spezifikationen, nachvollziehbare Regeln des ZephPacket-LoRa-Profils und eigene Vektor-Herkunft.
- **Arbeitspakete:** 1A Adressen, FCS, Framegrenzen und syntaktische Modulo-8-Frameprüfung. 1B passiver Klassifikator mit MeshCore-Headerprüfungen, versionierten Vektoren, Fehlerdiagnose und Typ-/Längenmatrix.
- **Abnahme und Regression:** Golden-Vektoren für UI/I/S/U, 36 Zielpräfixe, gültige und ungültige Maximalpfade, kurze S-/U-Frames und FCS-Fehler. Bei allen erwarteten Frames sind Bytes, Klassifikation und Fehlercode exakt. Kein TX-Einstieg. ASan/UBSan für den unterstützten Hostlauf. MeshCore-Framekorpus mit erwarteter Ausgangsklasse vergleichen.
- **Risiko:** AX.25-Spezifikation und historische Implementierungen unterscheiden sich bei VIA-Limits, reservierten Bits, PID und optionalen Typen. Die getestete Teilmenge explizit dokumentieren.

## Phase 2 – Gemeinsamer Radio Manager

**Status:** Die native SPI-/DIO-Anbindung ist auf `phase2-hardware-binding-reviewed` (`4d387af`) unabhängig offline geprüft. `codex/phase2-heltec-acceptance` bereitet den ersten RX-/CAD-only-Gerätetest für Heltec V3 BLE vor und korrigiert den nachgewiesenen RX-Recovery-Cachefehler. Der unabhängig geprüfte SX1262-Statusfix bestätigt CAD_CLEAR, CAD_BUSY und weiterlaufenden Empfang nach CAD auf dem Heltec mit BLE und UART. Die breitere RX-/CAD-Abnahme der übrigen Zielgeräte und Profile steht aus. Physischer LoRa-TX bleibt gesperrt und Duty-Cycle-RX bleibt deaktiviert. Zielgeräte-Zeitmessungen, RF-Ruhe sowie physischer TX-Start-/Abschlussnachweis und TX-Freigabe bleiben offen. Phase 3 bleibt an die Abnahme des Radio Managers gebunden. [Projektstand](PROJECT_STATUS.md#phase-2--erste-kontrollierte-geräteabnahme)

Der Drei-Heltec-Lauf bestätigt für zwei BLE-Dual-RX-Exemplare mit aktivem CAD die einmalige Zustellung der zehn Referenzframes und die AX.25-FCS-Verwerfung bei bestätigter LoRa-CRC. [Drei-Heltec-Lauf](docs/phase2-zephyr/HELTEC_DUAL_RX.md)

Der Sprint zum nativen AX.25-TX ergänzt den Simulatornachweis um den auf Heltec 1 beschränkten funktionalen Laborkandidaten. Die qualifizierte Messung bleibt ein eigener Schritt. [Sprint-2-Befund](docs/phase2-zephyr/HELTEC_NATIVE_TX.md) · [ADR 0010](docs/adr/0010-heltec-funktionaler-tx-labortest.md)

- **Umfang und Voraussetzung:** Bestehender MeshCore-Datenpfad mit TX-Baseline und geprüfter RX-/CAD-Abstraktion. Phasenübergreifend vorbereitbar ist das Fake-Radio.
- **Arbeitspakete:** Radio-Zustandsmaschine, RX- und TX-Besitz, Scheduler, gemeinsames Airtime-Gate, persistente beziehungsweise konservativ geschlossene Budgetwiederaufnahme, Fehler- und Diagnoseverträge. SX1262- und LR1110-Smoke-Builds. Interne Monitoring-Ereignisse früh festlegen.
- **Abnahme und Regression:** Null Budgetverletzungen bei unabhängig geprüften rollierenden Fenstern, einschließlich Mode-/Frequenzwechsel, Neustart, Admin-TX und fehlendem Callback. Genau ein Terminalstatus je angenommenem Auftrag. MeshCore-only-Baseline-Fixtures, Companion-Vertrag und Repeater-Routing vergleichen. Im freien simulierten Kanal unter zulässiger Mischlast jede durchgehend bereite Klasse innerhalb der im Testplan festgelegten maximalen Wartezeit bedienen.
- **Risiko:** Bestehende MeshCore-Fallbacks und Timer könnten einen zweiten TX-Pfad bilden. Unklare TX-Ausgänge und Stromverlust benötigen konservative Buchung.

## Phase 3 – KISS und erste Interoperabilität

**Status:** Geplant. HF-Versuche stehen unter separater Freigabe.

- **Heltec-Profile:** Getrennte BLE- und Wi-Fi-Builds haben Vorrang. Die bestehende Referenzgrenze von 120 Kontakten bleibt erhalten. Eine Erhöhung ist eine optionale Optimierung nach integrierter Last- und Reservemessung. [Transport-Baselines](docs/RESOURCE_BUDGET.md#heltec-v3-transport-baselines)
- **Umfang und Voraussetzung:** Codec und Radio Manager abgenommen. Heltec V3 zuerst. Testmodus und Referenzgerät sind versioniert.
- **Arbeitspakete:** KISS und UI zuerst über USB/Serial am Prüfplatz. Danach zwei primäre Heltec-Dual-Companion-Builds, je einer für BLE und für Wi-Fi/TCP. In jedem Build MeshCore Companion und den AX.25-Dienst gleichzeitig über den Haupttransport bereitstellen. Unbenutzten drahtlosen Stack über Kconfig ausschließen. LinBPQ/BPQ32, unveränderte AXLoRaTNC-Station sowie LinFBB-Grundpfad prüfen. Frühe M1-/T1000-E-Laufzeit- und Präambelprüfungen.
- **Abnahme und Regression:** Je vorgesehener Kombination ein Host↔Funk-Rundlauf mit bytegenauer Prüfung in beide Richtungen. KISS-Framefragmentierung, Escapes, Backpressure und Reconnect ohne Modusverwechslung. Keine unbeabsichtigte Antwort oder Weiterleitung in der festgelegten Legacy-Matrix. Unveränderten MeshCore-Companion und -Repeater einbeziehen. Je ein gleichzeitiger MeshCore-/AX.25-Nachweis für BLE und Wi-Fi, einschließlich Kconfig-/Linker-Prüfung. Ein Offenbefund sperrt die betroffene Freigabekombination.
- **Risiko:** AXLoRaTNC-KISS-RX-Verhalten, kurze Präambel auf RX-Duty-Cycle, fehlende USB-Endpunkte, Heltec Wi-Fi/BLE-Speicherreserve. Natives AX.25 auf gemeinsamem PHY bleibt von den tatsächlich getesteten Profilen abhängig.

## Phase 4 – Connected Mode und WA8DED

**Status:** Geplant. SREJ ist nachgelagert. Modulo 128 ist optional.

- **Umfang und Voraussetzung:** Stabiler TX-Completion-Vertrag, Phase-3-Replays, Referenzclient und dokumentiertes WA8DED-Profil.
- **Arbeitspakete:** 4A L2 Modulo 8, Fenster, Flow Control und LoRa-Zeitmodell mit PACLEN-/MAXFRAME-Konfiguration. 4B WA8DED, L2-Schreibbesitz, Persistenztest, XPacket über direkten COM-Port. Optionaler Bridge-Prototyp nach Bedarf.
- **Abnahme und Regression:** Connect, Transfer, Disconnect, ACK-Verlust, RNR und REJ, Wraparound und N2 mit Fake Clock sowie gegen mindestens eine unveränderte AX.25-Gegenstelle prüfen. Kein T1-Start bei bloßer Queue-Annahme, nach sicherem Nicht-Senden kein Funk-Retry. Ein vollständiger XPacket-Connect mit binärem Transfer in beide Richtungen, Disconnect und Reconnect. KISS bleibt separat funktionsfähig, ohne konkurrierende L2-Antwort.
- **Risiko:** Peer-Timeouts, T1-Wartezeiten unter Duty Cycle, DED-Dialekte und fehlende Statusereignisse. Fristen und Fehlermeldungen für nicht mehr bedienbare Sitzungen abnehmen.

## Phase 5 – Dual-Protokoll-Repeater

**Status:** Geplant. UI-Digi kann nach Phase 3 beginnen.

- **Umfang und Voraussetzung:** Funktionierender Mischbetrieb und gemeinsame Budgetverwaltung. Für Connected-Digi zusätzlich 4A bzw. positive Connected-Mode-Referenztraces.
- **Arbeitspakete:** UI-Digi mit erlaubten Alias-/H-Bit-Regeln und begrenzter Dublettenerkennung. Connected-Digi als Folgepaket. MeshCore-only-, AX.25-only- und Dual-Rolle aus derselben Codebasis testen.
- **Abnahme und Regression:** Nächster Via-Hop, H-Bit, neu berechnete FCS und sonst Bytegleichheit. In einer definierten Mehrknoten-Topologie null falsche Weiterleitung, keine zusätzliche Schleife und legitime Connected-Retries passieren. Altes MeshCore-Routing und gemeinsames Budget unter paralleler Last erneut bestehen.
- **Risiko:** Zu breite Aliase, unzulässige Pfadänderung und UI-Deduplikation auf Connected-Verkehr. Ein externer Linklayer bleibt Eigentümer der Session.

## Phase 6 – Intelligentes Routing

**Status:** Forschungs- und Folgephase.

- **Umfang und Voraussetzung:** Stabiler Legacy-Digi-Pfad, passive Messdaten mit Provenienz und belastbare Budgetprüfung.
- **Arbeitspakete:** Gerichtete Nachbartabellen, Airtime-Kosten pro erfolgreich zugestelltem Byte, Pfadwahl unter Alterung/Fehlern und begrenzte bedarfsgesteuerte Messung. Primär Offline-Simulation. Aktive Steuerframes erst nach ADR und Freigabe. NET/ROM eigenständig entscheiden. FlexNet-inspiriertes Hop-by-Hop über lokale AX.25-Links bleibt eine unverbindliche [Forschungsoption](docs/ROUTING.md#langfristige-forschungsoption--hop-by-hop-mit-lokalen-ax25-links).
- **Abnahme und Regression:** Gegen statische und Hopcount-Pfade bei gleicher Last vergleichen. Auf mindestens einer vorher festgelegten asymmetrischen Modelltopologie niedrigere Airtime pro zugestelltem Byte bei mindestens gleicher Zustellquote. Routing-/Probe-Overhead innerhalb des vereinbarten Caps und des Gesamtbudgets, null Pfadschleifen in der Referenzmatrix. Betrieb transparenter Legacy-Digis regressieren. Simulation und HF-Messung getrennt ausweisen.
- **Risiko:** Lückenhafte Beobachtung, asymmetrische oder korrelierte Verluste und alte Angaben. Pfadverbesserungen und Hardware-Reichweiten nicht aus synthetischen Lasten ableiten.

## Phase 7 – Plattformqualifikation und Monitoring

**Status:** Geplant. Build- und Transport-Smokes starten früher. Optionale Hardware folgt nach den drei Primärplattformen.

- **Umfang und Voraussetzung:** Stabile Kernfunktionen für die freizugebenden Profile, Ressourcen- und Energieziele je Board, dokumentierte Clientmatrix.
- **Arbeitspakete:** Vollständige Companion-/Repeater-Abnahme Heltec V3, ThinkNode M1 und T1000-E. Passives Monitoring-Profil, Energieoptimierung, optional ein OnAir-Adapter. Später XIAO nRF52840 mit Wio-SX1262-Kit, RAK4631 oder weitere Boards.
- **Abnahme und Regression:** Alle sechs Kernprofile in der für jedes Board vorgesehenen Kombination bauen. Pro Board mindestens je ein Dual-Companion- und Dual-Repeater-Durchlauf, inklusive gegenläufiger Frame- und Legacy-Tests. Jede ausgeschriebene Transportfunktion nachweisen. Die getrennten Heltec-BLE-/Wi-Fi-Profile sind verpflichtend. Kombination von BLE und Wi-Fi nur als optionale Abnahme nach vollständiger Integration und gemessenen Reserven. Bestehende Kontaktlimits, AX.25-Funktionalität und Stabilitätsreserven dabei erhalten. Observer im Testaufbau mit null TX. Verlust der Diagnosedaten ist messbar und blockiert die Funkpfade nicht.
- **Risiko:** Nicht gleiche Radiofamilien, Boardrevisionen, USB-Topologie und RAM-/Energiegrenzen. Messszenario und genaue Freigabekombination Bestandteil der Veröffentlichung.

## Erstes Implementierungsarbeitspaket 1A

**Umgesetzt:** Portabler AX.25-Framecodec für Modulo-8-UI/I/S/U einschließlich Adressierung, Längenprüfung und FCS. Eingabe und Ausgabe sind Bytefelder mit expliziter Länge, nachvollziehbarem Fehlercode und Aufruferpuffer. Der Codec arbeitet deterministisch und ohne Heap, I/O oder Zephyr-Treiber. Typabhängige PID-/Info-Regeln und das unterstützte Via-Limit vor der Implementierung im eigenen Protokollprofil festhalten. Grenzfälle für noch unentschiedene Legacy-Varianten bleiben als offene Testfälle sichtbar.

Lieferumfang sind Codec-Dateien und API, ein nativer Hosttest, unabhängige Golden-Vektoren mit Herkunftsangaben und eine ergänzte Protokollmatrix. Abnahme umfasst alle 36 Zielzeichen, exakte Vektoren für jede aktive Frameklasse, SSID-/H-/C-/Endbit-Grenzfälle, 17- und 255-Byte-Funkframes, abgeschnittene Adressen/Control/PID, falsche FCS und Überlängen. Positiv- und Negativkorpus unter ASan/UBSan ausführen, soweit verfügbar. Die bisherige Evaluierung und produktive Projekte bleiben dabei unberührt. Radioeingriff, passive Klassifikation, KISS und L2-Zustandsmaschine folgen als separate Pakete. Damit ist 1A auch ohne Gerätezugang oder aufgelösten ZInkCore-Build ausführbar.
