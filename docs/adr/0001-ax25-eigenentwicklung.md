# ADR-0001 – Eigenständiger AX.25-Stack

**Entschieden am 7. Dezember 2026.**

Die Evaluierung fand technische Wiederverwendungsmöglichkeiten und keinen belastbaren Lizenzgrant für AXLoRaTNC. ZephPacket baut den Codec, Modulo-8-L2, AX.25-Hostdienste und Digi-Regeln eigenständig nach öffentlichen Spezifikationen. MIT ist die geplante Lizenz für diese neuen Beiträge. AXLoRaTNC bleibt externer Referenzpeer. Der in der Evaluierung betrachtete Import ist damit abgelöst.

Die Folge ist eigener Aufwand für Golden-Vektoren, L2- und Hostmode-Interop. Schon die erste Änderung dokumentiert Spezifikationsabschnitt, Dateihistorie, Testdatenherkunft und geplante Lizenz. Legacy-Abweichungen werden als Testergebnis und eigene Profilentscheidung erfasst. [Lizenzierung](../LICENSING.md) · [Protokolle](../PROTOCOLS.md)
