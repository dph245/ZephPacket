# ADR-0002 – Ein Funkbesitzer und ein Airtime-Budget

**Entschieden am 7. Dezember 2026.**

Zwei unabhängige LoRa-Wireformate nutzen einen gemeinsamen Funkchip. RX-Klassifikation erfolgt vor der Zustellung. Ungültige, unbekannte und mehrdeutige Frames dürfen keinen TX auslösen. ZInkCore-Radio und vorhandene CAD-Reparaturen bilden die Hardwaregrenze. Das MeshCore-Wireformat bleibt im getesteten Kompatibilitätsumfang erhalten.

Alle TX-Pfade einschließlich Administration verwenden dieselbe Admission und Abrechnung. Resets sowie Modus- und Profilwechsel erhalten konservativ den bisherigen Budgetverbrauch. Der AX.25-Antworttimer zählt ab tatsächlichem TX-Ende. Wahl des Journals, Scheduling-Gewichte und Chip-/Präambeltests sind offen. [Architektur](../ARCHITECTURE.md) · [Teststrategie](../TEST_STRATEGY.md)
