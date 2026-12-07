# ADR-0002 – Ein Funkbesitzer und ein Airtime-Budget

**Entschieden am 7. Dezember 2026.**

Zwei unabhängige LoRa-Wireformate nutzen einen gemeinsamen Funkchip. RX-Klassifikation erfolgt vor der Zustellung. Ungültige, unbekannte und mehrdeutige Frames dürfen keinen TX auslösen. ZInkCore-Radio und vorhandene CAD-Reparaturen bilden die Hardwaregrenze. Das MeshCore-Wireformat bleibt im getesteten Kompatibilitätsumfang erhalten.

Alle TX-Pfade einschließlich Administration verwenden dieselbe Admission und Abrechnung. Resets sowie Modus- und Profilwechsel erhalten konservativ den bisherigen Budgetverbrauch. Der AX.25-Antworttimer zählt ab tatsächlichem TX-Ende. Wahl des Journals, Scheduling-Gewichte und Chip-/Präambeltests sind offen. [Architektur](../ARCHITECTURE.md) · [Teststrategie](../TEST_STRATEGY.md)

Arbeitspaket 1B setzt die Klassifikation als nebenwirkungsfreie Funktion um und ist freigegeben. Die RX-Grenze muss positive PHY-Integrität angeben. Ungültige, unbekannte und mehrdeutige Ergebnisse haben keinen Zielstack. Bei positiven Ergebnissen bleiben MeshCore-Authentifizierung und die Entscheidung über Antworten oder Routing Arbeit des zuständigen Stacks. Die Integration dieses Übergangs und der Sendesperre in Firmware gehört zu Phase 2. [Nachweise](../../PROJECT_STATUS.md#arbeitspaket-1b)

Der Phase-2-Hostkern reserviert Kontrollressourcen pro Protokoll und benutzt gleich gewichtete Airtime-Konten innerhalb der Daten- und Kontrollklassen. Konservative Abrechnung in festen Zeitabschnitten erlaubt eine begrenzte Historie je Beobachtungsband. Der erste Neustartpfad wartet ab bestätigter Funkruhe ein volles Fenster. Ein persistentes Journal für schnellere Wiederaufnahme bleibt optional. Der Hostkern prüft Besitz, Sperren und Ergebnisvertrag mit Fake-Radio und unabhängiger Intervallrechnung. [Architektur](../ARCHITECTURE.md#hardwareunabhängiger-stand-in-phase-2)

Am ZInkCore-Baseline-Pin hat `Dispatcher::checkSend` einen konfigurierbaren `cad.ceiling`-Pfad über `startSendRawNoLbt`. `KissModem::processTx` greift ebenfalls direkt auf das Radio zu. Für die spätere Integration müssen alle entsprechenden Aufrufer durch die gemeinsame Admission laufen. Die Abbildung des `cad.ceiling`-Verhaltens im MeshCore-only-Profil und seine Zulässigkeit je Betriebsprofil bleiben offen. Der Fake-Radio-Stand führt bei CAD-busy nur Backoff aus. Ein abweichendes Firmware-Verhalten erfordert eine vorab dokumentierte Entscheidung mit Regression. [Integrationsbefund](../../PROJECT_STATUS.md#offene-integrationsentscheidungen)
