# Architekturentscheidungen

| ADR | Status | Thema |
| --- | --- | --- |
| [0001](0001-ax25-eigenentwicklung.md) | Entschieden | Eigenständige AX.25-Implementierung mit Herkunftsnachweis |
| [0002](0002-gemeinsamer-radio-manager.md) | Entschieden | Native Koexistenz und verbindliche gemeinsame Airtime-Admission |
| [0003](0003-dienste-und-transporte.md) | Entschieden | Logische Dienste und eindeutiger AX.25-L2-Eigentümer |
| [0004](0004-plattformen-und-rollen.md) | Entschieden | ZInkCore als Basis und sechs Kernprofile |
| [0005](0005-routingstrategie.md) | Leitentscheidung, Detailentwurf offen | Klassisches Digi vor intelligenter Pfadauswahl |
| [0006](0006-phase2-offline-kandidaten.md) | Passives Profil | Passiver Zephyr-Pfad und gesperrter physischer TX |
| [0007](0007-phase2-meshcore-rx.md) | Offline geprüft | MeshCore-RX-Erkennung und unveränderte Dispatcher-Übergabe |
| [0008](0008-phase2-adapter-offline.md) | Offline geprüft | Gemeinsamer SX1262-/LR1110-Adapter im Zephyr-Simulator |
| [0009](0009-phase2-hardware-binding.md) | RX/CAD auf Heltec erprobt | Native SPI-/DIO-Bindung für RX und CAD-only sowie Radiodiagnose |
| [0010](0010-heltec-funktionaler-tx-labortest.md) | Funktionaler Labortest | Einmaliger AX.25-UI-Auftrag auf Heltec 1 und spätere physische TX-Qualifikation |

Review- und Freigabeangaben in früheren ADRs dokumentieren den jeweiligen Kandidaten. Der aktuelle Funktionsstand steht im [Projektstand](../../PROJECT_STATUS.md), der Prüfumfang in der [Teststrategie](../TEST_STRATEGY.md).

Jeder ADR hält Kontext, Entscheidung, Folgen und offene Detailfragen fest. Bei Änderung einen Nachfolger verlinken und den früheren Beschluss als abgelöst kennzeichnen.
