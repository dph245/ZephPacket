# Architekturentscheidungen

| ADR | Status | Thema |
| --- | --- | --- |
| [0001](0001-ax25-eigenentwicklung.md) | Entschieden | Eigenständige AX.25-Implementierung mit Herkunftsnachweis |
| [0002](0002-gemeinsamer-radio-manager.md) | Entschieden | Native Koexistenz und verbindliche gemeinsame Airtime-Admission |
| [0003](0003-dienste-und-transporte.md) | Entschieden | Logische Dienste und eindeutiger AX.25-L2-Eigentümer |
| [0004](0004-plattformen-und-rollen.md) | Entschieden | ZInkCore als Basis und sechs Kernprofile |
| [0005](0005-routingstrategie.md) | Leitentscheidung, Detailentwurf offen | Klassisches Digi vor intelligenter Pfadauswahl |
| [0006](0006-phase2-offline-kandidaten.md) | TX-Sperre und Ereignispfad gültig | Passiver Zephyr-Pfad und gesperrter physischer TX |
| [0007](0007-phase2-meshcore-rx.md) | Unabhängig freigegeben | MeshCore-RX-Erkennung und unveränderte Dispatcher-Übergabe |
| [0008](0008-phase2-adapter-offline.md) | P2-Korrektur zur unabhängigen Nachprüfung | Gemeinsamer SX1262-/LR1110-Adapter im Zephyr-Simulator |

Jeder ADR hält Kontext, Entscheidung, Folgen und offene Detailfragen fest. Bei Änderung einen Nachfolger verlinken und den früheren Beschluss als abgelöst kennzeichnen.
