# ZephPacket

ZephPacket ist ein experimentelles Zephyr-Projekt für MeshCore und klassisches AX.25 Packet Radio auf LoRa-Hardware. Beide Protokolle sollen auf demselben LoRa-Kanal mit ihrem jeweiligen Wireformat arbeiten. Ein gemeinsamer Radio Manager koordiniert Empfang, Sendezugriff und Airtime. Vorhandene MeshCore-Companions und -Repeater sollen im bisherigen Netz weiterarbeiten können. Unveränderte Geräte dienen als Gegenstellen für Kompatibilitätstests.

ZInkCore ist die technische Basis. Der AX.25-Stack entsteht eigenständig nach öffentlichen Spezifikationen. AXLoRaTNC dient als externe Gegenstation. MeshCore-Apps, XPacket, LinBPQ/BPQ32 und LinFBB sind Interoperabilitätsziele. Mailbox und BBS laufen auf externen Hosts.

Die ersten Zielgeräte sind Heltec V3, ThinkNode M1 und SenseCAP T1000-E. Die aktuelle Geräteintegration konzentriert sich auf Companion und passiven Dual-RX.

## Projektstand

Der AX.25-Codec, der RX-Klassifikator und der gemeinsame Radio Manager sind umgesetzt. Auf Heltec V3 sind MeshCore-/AX.25-Empfang und CAD mit Referenzframes geprüft. Ein AX.25-UI-Laborauftrag erreichte den Chipabschluss mit Airtime-Buchung. Der Empfang dieses Auftrags, regulärer Mischbetrieb mit TX und die geplanten Hostdienste stehen aus. [Wiedereinstieg](PROJECT_STATUS.md) · [Roadmap](ROADMAP.md)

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
| Funktionsprüfungen und Speichergrenzen | [Teststrategie](docs/TEST_STRATEGY.md) · [Ressourcenbudget](docs/RESOURCE_BUDGET.md) |
| Entwicklung, Lizenz und Herkunft | [AGENTS.md](AGENTS.md) · [Lizenzierung](docs/LICENSING.md) · [Architekturentscheidungen](docs/adr/README.md) |
