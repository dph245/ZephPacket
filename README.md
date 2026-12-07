# ZephPacket

ZephPacket ist eine geplante Zephyr-Funkplattform für MeshCore und klassisches AX.25 Packet Radio. Beide Protokolle sollen auf demselben LoRa-Kanal mit ihrem jeweiligen Wireformat arbeiten. Ein gemeinsamer Radio Manager koordiniert Empfang, Sendezugriff und Airtime. Vorhandene MeshCore-Companions und -Repeater sollen im bisherigen Netz weiterarbeiten können. Die Koexistenz mit unveränderten Geräten gehört zur Abnahme.

ZInkCore ist die technische Basis. Der AX.25-Stack entsteht eigenständig nach öffentlichen Spezifikationen. AXLoRaTNC dient als externe Gegenstation. MeshCore-Apps, XPacket, LinBPQ/BPQ32 und LinFBB sind Interoperabilitätsziele. Mailbox und BBS laufen auf externen Hosts.

Die ersten Zielgeräte sind Heltec V3, ThinkNode M1 und SenseCAP T1000-E. Companion, Digipeater und Dual-Repeater werden aus derselben Codebasis gebaut. Ein späterer Observer soll beide Protokolle passiv erfassen.

## Projektstand

Der erste AX.25-Codec ist als eigenständige C99-Bibliothek umgesetzt. Funkintegration, Geräte- und Mischbetriebsabnahme stehen aus. [Wiedereinstieg](PROJECT_STATUS.md) · [Roadmap](ROADMAP.md)

## Native Linux-Hosttests

```sh
cmake -S . -B /tmp/zephpacket-host -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/zephpacket-host
ctest --test-dir /tmp/zephpacket-host --output-on-failure
```

Für die Sanitizer-Prüfung ein separates Buildverzeichnis mit `-DZEPHPACKET_SANITIZERS=ON` verwenden. Die Hosttests benötigen Python 3 für den Vergleich der unabhängigen Golden-Vektoren. Die Bibliothek allein kann mit `-DBUILD_TESTING=OFF` ohne Python gebaut werden. [Codec-API](include/zephpacket/ax25.h) · [Teststatus](PROJECT_STATUS.md)

## Dokumentation

| Thema | Dokument |
| --- | --- |
| Forschungsstand und weiterhin gültige Befunde | [Evaluierung](Evaluierung/README.md) · [Überführung in die Projektplanung](PROJECT_STATUS.md#überführung-der-evaluierung) |
| Module, Betriebsprofile, Funkplanung | [Architektur](docs/ARCHITECTURE.md) |
| AX.25, MeshCore, KISS und WA8DED | [Protokolle](docs/PROTOCOLS.md) · [Transporte](docs/TRANSPORTS.md) |
| Digi, dynamische Pfadauswahl und NET/ROM | [Routing](docs/ROUTING.md) |
| Abnahmematrix und Speichergrenzen | [Teststrategie](docs/TEST_STRATEGY.md) · [Ressourcenbudget](docs/RESOURCE_BUDGET.md) |
| Entwicklung, Lizenz und Herkunft | [AGENTS.md](AGENTS.md) · [Lizenzierung](docs/LICENSING.md) · [Architekturentscheidungen](docs/adr/README.md) |
