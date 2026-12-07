# Entwicklungsregeln für ZephPacket

## Auftrag und Grenzen

- Prüfe vor Änderungen [Projektstand](PROJECT_STATUS.md), [Roadmap](ROADMAP.md) und die einschlägigen [ADRs](docs/adr/README.md). Bearbeite den beauftragten Phasenumfang. Diese Dokumentation erteilt keine Freigabe zur Firmwareimplementierung, zum Flashen, zum Deployment oder zu HF-Aussendungen.
- Arbeite in ZephPacket. Bestehende Firmware-Repositories und Funkinfrastruktur dienen als lesende Referenz, sofern ein späterer Auftrag keine Änderung ausdrücklich freigibt. Erhalte den Forschungsstand unter `Evaluierung/` mit seinen ursprünglichen Aussagen und Quellen.
- Implementiere AX.25 aus den registrierten öffentlichen Spezifikationen und dem dokumentierten ZephPacket-Wireprofil. Übernimm aus AXLoRaTNC keine Implementierung, Struktur, Patches, Kommentare oder Test-Fixtures. Nutze das Programm als externen Peer. Prüfe neue Abhängigkeiten, Belege und Rechte vor dem Einbinden.
- Belasse MeshCore-Wireformat, Companion-API, Routing und vorhandene Konfiguration im vereinbarten Kompatibilitätsumfang. Kein stiller Abbau von Features, Kontaktlimits, Speicherpartitionen oder Transporten. Abweichungen vorab in einem ADR mit Regressionsnachweis festhalten. Ein optionaler Heltec-Build mit BLE plus Wi-Fi darf keine Kontaktlimits, AX.25-Funktionen oder betrieblichen Reserven verdrängen.
- Der Radio Manager besitzt den physischen Funkchip. Jede Aussendung läuft über denselben Admission- und Duty-Cycle-Pfad. CRC-fehlerhafte, unbekannte und mehrdeutige Frames führen zu keinem Protokoll-TX. Administrative Funktionen unterliegen denselben Sendegrenzen. Nach Neustart mit unbekannter Airtime-Historie bleibt TX bis zum Ablauf eines Beobachtungsfensters ab bestätigter Funkruhe gesperrt. Native Codec- und Radio-Änderungen mit CTest und getrenntem ASan/UBSan-Build prüfen. Golden-Vektoren und Airtime-Referenzrechnung bleiben von der Implementierung getrennt.
- KISS und WA8DED haben pro AX.25-Funkport einen eindeutigen L2-Eigentümer. Pfade für Transport, Framecodec, Linkzustand und Radiozugriff getrennt halten. AX.25-Code bleibt unabhängig von MCU, Funkchip, BLE, Netzwerk und persistentem Speicher.
- Halte Pools, Queues, Sitzungen und Zeitgrenzen explizit und begrenzt. Teste Ressourcenmangel, Wiederholungen und asynchrone Abschlüsse. Diagnose darf keine Aufträge erneut einreihen oder Speicher an einer blockierten Verbindung festhalten.
- Bei Änderungen am RX-Profil die 256 Startbytes, das versionierte MeshCore-Korpus und die deterministischen Fuzz-Seeds mitführen. Die spätere Radio-Anbindung darf nur bei bestätigter PHY-Integrität und eindeutiger Klasse an einen Stack zustellen. Die Klassifikation prüft die sichtbare Wirestruktur. Zustandsprüfung und Authentifizierung bleiben beim Protokollstack.

## Abschluss eines Arbeitspakets

- Neue Quell- und Testartefakte in der [Herkunftsdokumentation](docs/LICENSING.md) den Spezifikationsabschnitten, Rechten und Prüffällen zuordnen. Kennzeichne externe Mitschnitte, synthetische Vektoren und Messungen. Veröffentliche personenbezogene Frames nur mit geklärter Freigabe.
- Führe die Tests der beauftragten Phase und die betroffenen MeshCore-Regressionen aus. Berichte genaue Befehle, Revisionen, Plattform, Ergebnis, übersprungene Tests und Grenzen. Hosttests, Buildnachweis, HF-Tests und Anwenderabnahme sind separate Evidenz.
- Aktualisiere `PROJECT_STATUS.md`, Phasenstatus und betroffene ADRs am Phasenabschluss. Prüfe `AGENTS.md` auf veraltete Regeln und ändere nur dauerhaft relevante Vorgaben. Nenne diese Änderung im Abschlussbericht.
