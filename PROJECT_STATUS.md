# Projektstand

Stand 7. Dezember 2026. **Phase 0 ist dokumentarisch bearbeitet. Der reproduzierbare Build-Baseline-Lauf und die Freigabe des ersten Implementierungspakets stehen aus.** ZephPacket enthält Projekt- und Forschungsdokumentation. Es gibt noch keine ZephPacket-Firmware, Gerätefreigabe oder bestätigte Client-Kompatibilität.

## Wiedereinstieg

1. [ADR-0001](docs/adr/0001-ax25-eigenentwicklung.md), [Protokollprofil](docs/PROTOCOLS.md) und [Arbeitspaket 1A](ROADMAP.md#erstes-implementierungsarbeitspaket-1a) lesen.
2. Für den Codec das AX.25-Referenzdokument und das projektspezifische LoRa-Profil nach Abschnitt und Revision festhalten. Adressregeln, Längen und unabhängige FCS-Vektoren vor der Implementierung festlegen. Dazu sind weder ein Firmware-Build noch Hardware erforderlich.
3. Separat die Referenz-Builds in einer isolierten ZephPacket-Umgebung reproduzieren. Erst Phase 2 hängt vom reproduzierten MeshCore-/Radio-Baseline-Lauf ab. Die Erstqualifikation des LR1110 und der Speicherbedarf von BLE plus Wi-Fi beginnen früh und bleiben eigene Nachweise.

| Referenz | Eingefrorener Planungspunkt | Stand der Prüfung |
| --- | --- | --- |
| ZInkCore | `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` | Lokaler HEAD und Manifest geprüft. Bestehende Quellen und Patches sind Basis für den späteren Import. |
| Zephyr | `add26c03d61f469481fefca6256da82a3aff831a` plus importierte West-Module und ZInkCore-Patches | Hauptrevision geprüft. Aufgelöste Modulliste, Zephyr-SDK, Compiler, Board-Targets, Overlays, Kconfig und Binär-/Map-Fingerprints werden beim Baseline-Build festgeschrieben. |
| MeshCore-Referenz | `a2921870ce519bc05db29e1a8aa6d717ba19624c` | Protokollbefunde aus der archivierten Evaluierung. ZInkCore bleibt Integrationsbasis. |
| AXLoRaTNC-Gegenstation | Fork `a414031aba157a59ebbfd9158f95dc6718b12cb0`, Upstream `1d6b391d9ec9adda3103137161ccfe4900c6323c` | Archivierter Tree-Gleichstand. Eine Gegenstation für Phase 3 muss zusätzlich mit Board, Firmware-/Build-ID, Optionen und Funkprofil erfasst werden. |

[ZInkCore-West-Pin](https://github.com/dph245/ZInkCore/blob/015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4/zephcore/west.yml) · [Historische Commit- und Quellenprüfung](Evaluierung/quellen-und-frames.md)

## Überführung der Evaluierung

Die drei Dateien unter [Evaluierung](Evaluierung/README.md) bleiben als Forschungsergebnis erhalten. Die folgende Tabelle bestimmt, wie ihre Aussagen für ZephPacket weiterverwendet werden.

| Befund oder Ansatz der Evaluierung | Gültigkeit für die Projektplanung |
| --- | --- |
| Gültiges AX.25-Zielpräfix und akzeptierte MeshCore-Versionsbits sind an den gepinnten Ständen disjunkt. 36 alphanumerische Startzeichen wurden offline geprüft. | Gültig für die untersuchten Versionen und das definierte AX.25-Profil. Der strikte Dispatcher prüft den vollständigen Frame. MeshCore-Versionen erhalten eine Regression pro Upgrade. |
| AXLoRaTNC kann FCS-gültige Rohbytes trotz nicht erfolgreicher AX.25-Dekodierung an KISS ausliefern. | Gültiger Legacy-Befund. Die Gegenrichtung bleibt separat zu testen. Eine neue ZephPacket-Validierung korrigiert das Verhalten externer Geräte nicht. |
| Stock-Profile unterscheiden sich. Kurze AX-Präambel und RX-Duty-Cycle, CAD und SRD-Budget sind gesondert zu prüfen. | Gültig. Aus der beobachteten OpenWebRX-Anzeige folgt ein Empfangshinweis. Installiertes Decoder-Binary, genaue Ursache des Labels und produktiver Mischbetrieb bleiben offen. |
| Bestehende CAD-Korrekturen und Radio-Abstraktion eignen sich zur Wiederverwendung. | Gültig. SX1262 und LR1110 einzeln qualifizieren. Das absolute Budget liegt künftig unterhalb aller Sender. |
| AXLoRaTNC-Codec, L2, Hostmode und Digi nach Lizenzklärung übernehmen. | Durch eigenständige Implementierung abgelöst. Die Lizenzklärung für eine AXLoRaTNC-Codeübernahme ist aus dem kritischen Pfad entfernt. |
| AXLoRaTNC-Ded-Native-Tests brachen beim fehlenden `d_upath` ab. | Dokumentiertes Verhalten der Referenz. Für ZephPacket ein Anlass für einen neuen Persistenztest auf Basis der eigenen Hostmode-Konfiguration. |
| Firmware-Mailbox und Übernahme eingebauter Anwendungsdienste wurden als spätere Möglichkeiten betrachtet. | Firmware-BBS ist ausgeschlossen. Externe Dienste werden über KISS/WA8DED angebunden. NET/ROM ist eine spätere separate Interoperabilitätsfrage. |
| Grobe Machbarkeit und frühere Speicherzahlen. | Historische Ausgangsdaten. Die Budgetgrenzen und die Freigabe brauchen neue Messungen an der festgeschriebenen Kombination aus Board, Rolle und Transport. |

## Offene Entscheidungen und Nachweise

| Thema | Termin und Entscheidungskriterium |
| --- | --- |
| On-Air-Profil und zulässiger Betrieb | Vor HF-Abnahme. Aktive MeshCore-Konfiguration, erlaubtes SRD-/Amateurfunkprofil, belegte Bandbreite, ERP, Präambel und Rückfall auf Dauer-RX messen. |
| MeshCore-Integration und Budgetjournal | Vor produktivem TX in Phase 2. Integrationsstelle anhand Baseline belegen. Ausfallsichere Airtime-Abrechnung gegen unabhängige Fensterrechnung prüfen. |
| AX.25-Profilgrenzen | In 1A sechs Via-Felder als Startannahme für AXLoRaTNC-Interop prüfen. TAPR-Profil, zulässige Legacy-Bits und PID-Escape als dokumentierte Entscheidungen festziehen. |
| Dienste auf einem Board | USB-Zuordnung, BLE-Client und Wi-Fi-Betrieb anhand der tatsächlichen Boardrevision und Speicherreserve qualifizieren. Kompatibilitätsmatrix erst nach Tests füllen. |
| XPacket und COM-Bridge | Direkt über USB/Serial qualifizieren. Bridge gesondert nach Clientbedarf, Framing und Latenz bewerten. |
| Intelligentes Routing und NET/ROM | Modell, Nutzen, Overhead und Interoperabilität sind Forschungsfragen der Phase 6. Aktive Routing-/Messframes brauchen einen eigenen ADR und eine HF-Freigabe. |
