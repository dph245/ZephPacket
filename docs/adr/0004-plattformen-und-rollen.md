# ADR-0004 – Eine Codebasis und getrennte Build-Profile

**Entschieden am 7. Dezember 2026.**

ZInkCore am dokumentierten Pin ist die Basis. Heltec V3, ThinkNode M1 und SenseCAP T1000-E bilden den ersten Plattformumfang. Mehrere Companion-/Repeater-Profile und ein späterer passiver Observer stammen aus derselben Codebasis. Devicetree beschreibt die Hardware. Kconfig ermöglicht unabhängige Auswahl von Funkprotokoll, Geräterolle und Hosttransport und regelt Funktionen und Limits. Bestehende MeshCore-Infrastruktur wird schrittweise ergänzt und benötigt keine Migration.

M1- und LR1110-Builds gehören früh in die Prüfung. BLE/Wi-Fi-Gleichzeitigkeit und Kontakterhalt brauchen Messung. Die finalen per Board/Rolle erlaubten Ressourcenkombinationen stehen aus. [Architektur](../ARCHITECTURE.md#build--und-betriebsprofile) · [Ressourcenbudget](../RESOURCE_BUDGET.md)
