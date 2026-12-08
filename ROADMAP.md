# Roadmap

Stand 8. Dezember 2026. Die Phasen ordnen Arbeit und technische Abhängigkeiten. Details zum implementierten und getesteten Stand stehen im [Projektstand](PROJECT_STATUS.md). Der [Testumfang](docs/TEST_STRATEGY.md) richtet sich nach der Änderung und dem betroffenen Geräteprofil.

## Phase 0 – Projektgrundlagen

Die reproduzierte ZInkCore-Baseline liefert Firmware-Pins, Referenz-Builds und Speicherwerte. Heltec BLE und Wi-Fi haben getrennte Referenzprofile. [Baseline 0A](docs/baseline/README.md)

## Phase 1 – AX.25-Codec und passive Klassifikation

Der portable Codec für Modulo-8-UI/I/S/U und die PHY-geprüfte Klassifikation sind umgesetzt. Die Zephyr-Companion-Kandidaten geben gültige MeshCore-Frames an den bestehenden Dispatcher weiter und beobachten AX.25 im Dual-Profil. [Codec und Klassifikation](PROJECT_STATUS.md#arbeitspaket-1b)

## Phase 2 – Gemeinsamer Radio Manager

Für Heltec V3 sind Dual-RX und CAD mit Referenzframes belegt. Ein Heltec-Laborimage hat einen AX.25-UI-Einzelauftrag bis zum Chipabschluss und zur Airtime-Buchung ausgeführt. Als Nächstes den Empfang dieses Auftrags und den anschließenden MeshCore-Empfang erfassen. Regulärer MeshCore-TX und beliebiger AX.25-TX sind in den ZephPacket-Kandidaten noch nicht verfügbar. Den gemeinsamen Sendeweg schrittweise auf dem jeweiligen Zielprofil prüfen. Physische Start- und Endzeit separat messen, wenn eine Funktion auf diesen Zeiten beruht. [Heltec-Laborbefund](docs/phase2-zephyr/HELTEC_NATIVE_TX.md)

## Phase 3 – KISS und erste Interoperabilität

Mit KISS über USB/Serial und einem AX.25-UI-Rundlauf beginnen. Host-Framing, Puffergrenzen und Wiederverbindung lassen sich bereits offline prüfen. Funkrundläufe nutzen einen funktionierenden gemeinsamen Sendeweg und eine unveränderte AX.25-Gegenstelle. Für Heltec bleiben BLE und Wi-Fi getrennte Dual-Companion-Ziele mit je 120 MeshCore-Kontakten. Pro angebotenem Transport den gemeinsamen Betrieb der Dienste prüfen. LinBPQ/BPQ32, LinFBB und AXLoRaTNC sind Interoperabilitätsziele.

## Phase 4 – Connected Mode und WA8DED

Modulo-8-L2 mit Connect, Transfer, Wiederholungen und Disconnect ergänzen. T1 braucht einen verlässlichen TX-Endbezug. KISS und WA8DED behalten je Funkport einen eindeutigen L2-Eigentümer. XPacket zuerst über direkten COM-Zugang prüfen. Bridge, SREJ und Modulo 128 bleiben Optionen.

## Phase 5 – Dual-Protokoll-Repeater

Auf stabilem Mischbetrieb aufbauen. Zuerst UI-Digipeating mit Alias, H-Bit, FCS und begrenzter Dublettenerkennung prüfen. Bestehendes MeshCore-Routing gegen die Baseline vergleichen. Connected-Digipeating folgt bei Bedarf mit eigenen Peer-Traces.

## Phase 6 – Intelligentes Routing

Forschungsoption nach stabilem Legacy-Digipeating. Airtime, Zustellung und Zusatzverkehr zunächst offline vergleichen. NET/ROM und FlexNet-inspirierte Verfahren bleiben getrennte Optionen. [Routingideen](docs/ROUTING.md)

## Phase 7 – Plattformen und Monitoring

Die benötigten Companion- und Repeater-Profile auf Heltec V3, ThinkNode M1 und SenseCAP T1000-E schrittweise prüfen. Ergebnisse gelten für die tatsächlich getestete Kombination aus Board, Rolle, Transport und Funkprofil. Prüfungen auf weiteren Boards und ein passives Monitoring-Profil folgen nach Bedarf. Ein kombinierter Heltec-BLE-/Wi-Fi-Build bleibt optional und setzt ausreichende Speicherreserven und unveränderte Kontaktlimits voraus.
