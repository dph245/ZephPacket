# Transportarchitektur

Die Tabelle ist das Zielbild. Ein Häkchen in der späteren Kompatibilitätsmatrix braucht einen Nachweis aus Boardrevision, Kconfig, Betriebssystem und getesteter Clientversion.

| Logischer Dienst | BLE | Wi-Fi/TCP | USB/Serial |
| --- | --- | --- | --- |
| MeshCore Companion | Bestehendes GATT | Bestehendes MeshCore-Companion-Profil | Bestehendes Companion-Framing |
| AX.25 KISS | Eigener binärer Dienst | Eigener TCP-Port | Binärer CDC-/UART-Kanal |
| WA8DED | Eigener binärer Dienst | Eigener TCP-Port | Eigener CDC-/COM-/UART-Kanal |
| Administration | Eigener autorisierter Endpunkt | Eigener autorisierter Endpunkt | Eigener Port oder feste Service-Zuordnung |
| Passives Monitoring | Optional | Optional | Optional |

Für Heltec V3 sind getrennte Dual-Companion-Builds mit BLE bzw. Wi-Fi primär. Jeder Haupttransport bietet MeshCore Companion und gleichzeitig den ausgewählten AX.25-Hostdienst. USB/Serial ist ein eigenständiges, hardwareabhängiges Zusatzangebot. Der ungenutzte drahtlose Stack wird zur Compilezeit ausgeschlossen. Die kombinierte BLE-/Wi-Fi-Variante ist ein optionaler Zusatz ohne verpflichtende Abnahme. [Heltec-Buildmatrix](RESOURCE_BUDGET.md#heltec-v3-buildmatrix)

Jeder Adapter verwaltet die Transportverbindung, Stückelung, Wiederzusammensetzen bei Bedarf, Lese- und Schreibpuffer, Backpressure und Shutdown. Das logische Protokoll entscheidet über seine Framegrenze. Ein TCP-Read, eine GATT-Schreiboperation oder eine USB-Übertragung kann einen Teilframe oder mehrere Frames enthalten. Parserzustand ist pro Verbindung isoliert. Beim erneuten Verbindungsaufbau werden unvollständiges Framing und offene Anfragen definiert verworfen. Keine automatische Protokollwahl anhand des Bytestroms.

## Exklusiver AX.25-L2-Eigentümer

Je logischem AX.25-Funkport arbeitet entweder ein KISS-Host als L2-Eigentümer oder WA8DED mit lokalem L2. Endpunkte können parallel erreichbar sein. Eine eindeutige Schreib-/Sitzungsfreigabe gilt pro Port unabhängig vom Transport. Inaktive Endpunkte senden keine Antworten. Beobachtung läuft über einen explizit passiven Dienst. Beim Besitzerwechsel aktive Links definiert beenden, ausstehende TX-Aufträge und Parserzustände abgrenzen und den neuen Besitzer erst nach Abschluss freigeben. Digi ist eine getrennte Rolle mit Weiterleitungsregeln, ohne automatische lokale Connected-Mode-Endpunkte. MeshCore nutzt seinen eigenen Companion-Vertrag auch bei aktivem AX.25.

## BLE

MeshCore-GATT-UUIDs, Attribute, Verhalten bei Verbindung/Paarung und Client-Framing vergleichen. AX.25-Dienste erhalten eigene Zuordnung, UUIDs und binäres Framing, das im Projekt spezifiziert wird. Es ist zu prüfen, ob zwei Dienste bei einer oder mehreren Verbindungen gleichzeitig nutzbar sind. MTU, GATT-Fragmentierung, Credits und Queue-Limits bei langsamen oder abbrechenden Empfängern messen. KISS/WA8DED über BLE erfordert einen kompatiblen Client oder eine Bridge. Veröffentlichung eines GATT-Diensts allein schafft keine COM-Kompatibilität.

## Wi-Fi und TCP

Auf Heltec V3 vorgesehen. MeshCore-TCP-Endpunkt mit bestehenden Apps regressieren. KISS, WA8DED, Administration und gegebenenfalls Monitoring erhalten eigene konfigurierbare Listener. Bindungsinterface, Zugriffsmodell und maximale Clientzahl ausdrücklich konfigurieren. Eine ungeschützte Binärschnittstelle soll weder öffentlich gebunden sein noch administrative Rechte erben. Für Standardclients mit Klartext-TCP einen lokal begrenzten oder anderweitig abgesicherten Betrieb dokumentieren. Puffer und Timeouts pro Client begrenzen. Ein langsamer Client darf den Radio-Executor nicht aufhalten. Reconnects übernehmen keine alte TX-Berechtigung automatisch.

## USB und serielle Anschlüsse

Auf M1 und T1000-E vorhandene USB-CDC-Unterstützung als Ausgangspunkt verwenden. Heltec V3 je Boardrevision auf native USB-Funktion, USB-UART und Boot-/Diagnosekonflikte prüfen. Mehrere CDC-Funktionen brauchen eindeutige Interface-IDs, stabile Zuordnung am Host und einen Test neben Bootloader/Logs. Bei nur einem nutzbaren Bytekanal Dienst fest konfigurieren, beispielsweise MeshCore über BLE plus KISS oder WA8DED über USB. Logs und Administration bleiben vom Binärport getrennt. Zephyr-API und Anzahl gleichzeitig verfügbarer USB-Interfaces am gepinnten West-Stand testen.

## COM-Bridge

Kleine externe Bridge nur als optionales Arbeitspaket nach der direkten COM-Abnahme. Sie kann eine BLE- oder TCP-Sitzung bytegetreu auf ein Pseudoterminal bzw. einen virtuellen COM-Port abbilden. XPacket läuft beispielsweise in einer DOS-Umgebung mit zugeordnetem COM-Port. Direktes USB/Serial bleibt der Referenzpfad. TCP als erster Bridge-Kandidat ist sinnvoll, sofern der Host die Portzuordnung unterstützt. BLE braucht zusätzlich Framing, Wiederverbindung, Queue-Grenzen, Windows-/Linux- und Pairing-Prüfung. Die Bridge implementiert kein AX.25-L2. Akzeptanz verlangt identische DED-Kommandos, verlässliche Statusereignisse und Polling ohne unbeabsichtigtes Timingverhalten. Eine Bridge ist keine Voraussetzung für Codec, KISS oder die erste XPacket-Abnahme. [Hostmode-Abnahme](TEST_STRATEGY.md#anwendungen-und-transporte)
