# Zielarchitektur

## Schichten und Verträge

| Zuständigkeit | Vertrag |
| --- | --- |
| Board und LoRa-Treiber | Devicetree beschreibt Funkchip, Pins, Takt, FEM und Schnittstellen. ZInkCore-`LoRaRadio`, chipbezogene Operationstabellen und geprüfte CAD-Patches bilden die Hardwaregrenze. |
| Radio Manager | Ein Executor besitzt Treiber, Funkprofil und den halbdublexen Funkzustand. Callbacks melden Ereignisse. Weder Protokollmodule noch Host-Verbindungen greifen direkt auf das Funkgerät zu. |
| RX-Klassifikation | Prüft PHY-Status, Längen und Protokollstruktur vor jeder aktiven Zustellung. Ergebnis ist MeshCore, AX.25, unbekannt, ungültig oder mehrdeutig. Nur eindeutig gültige Frames gehen an genau einen Stack. |
| Protokolle | MeshCore erhält Rohbytes mit Metadaten über seinen bestehenden Empfangsvertrag. AX.25 trennt Codec, optionales L2, transparentes Digi und spätere Routinglogik. Jedes L2 hat einen Executor und eigene Zustandsdaten. |
| Dienste und Transporte | Companion, KISS, WA8DED, Administration und Monitoring besitzen eigene logische Endpunkte. Adapter verbinden sie mit BLE, TCP bzw. USB/Serial. [Transportarchitektur](TRANSPORTS.md) |

Auf RX besitzt der Radio Manager den Frame bis zur Übergabe. Der Frame enthält unveränderte Bytes, Profil-ID, monotonen Empfangszeitpunkt, Länge und die tatsächlich verfügbaren Empfangsmetadaten. Bei fehlenden PHY-CRC-Flags muss die Boardintegration den effektiven Treibervertrag belegen. Fehlerframes gehen nur an begrenzte Diagnose. Beim MeshCore-only-Profil bleibt der bestehende Decoderpfad einschließlich etablierter Logging-/Statistikverträge die Vergleichsbasis. Für Dual Mode den Eingriff vor dem MeshCore-Parser beginnen und Dispatch-, Callback- und Telemetrieverhalten gegen die Baseline testen. [Funk- und Dispatcher-Befunde](../Evaluierung/README.md#zielarchitektur)

Ein TX-Auftrag enthält einen Besitz-Handle, Protokoll und Klasse, Profilgeneration, Länge, frühesten Zeitpunkt und optionale Deadline. Der Manager quittiert die Annahme separat. Er meldet für jeden akzeptierten Auftrag genau ein Endergebnis an den ursprünglichen Auftraggeber. Es enthält entweder den tatsächlichen TX-Endzeitpunkt, den Grund einer Verwerfung vor TX oder einen Fehler mit eindeutigem bzw. unklarem Sendeausgang. CAD-busy ist ein Aufschub. Treiber- oder Profilgeneration und Auftrag-ID schützen vor verspäteten Ereignissen. Der Manager gibt Puffer auch bei Reset, Disconnect und Timeout definiert frei. Die Rückmeldung zum AX.25-Stack enthält einen Bezug zur Link-ID und Sequenznummer.

## Funkplanung und gemeinsames Airtime-Budget

- MeshCore behält Paketklassen und Weiterleitungsregeln. Der Radio Manager arbitriert sendefertige Aufträge zwischen den Protokollen. Fällige ACKs und Kontrollframes bekommen begrenzten Vorrang. Faire Verteilung wird in Airtime gemessen. Dauerhaft sendebereite Klassen müssen bei verfügbarem Budget und machbarer Last innerhalb einer dokumentierten Bediengrenze Fortschritt machen. Konkrete Gewichte und Bediengrenzen werden mit Phase-2-Lastprofilen festgelegt.
- Vor TX gelten RX-Busy, CAD/Backoff, dann die verbindliche Budget-Admission. Die bestehende ZInkCore-Implementierung für CAD und Treiberrückkehr wird an dieser Stelle eingebunden. CAD ersetzt weder eine Empfangsprüfung auf versteckte Stationen noch den Nachweis eines regulatorischen LBT-Verfahrens.
- Der Budgetzähler gilt pro Gerät und zutreffendem Beobachtungsband. Jede Modulation zählt, einschließlich Retries, Digis, Routenmeldungen, Tests und administrativer Aussendungen. Konservative Reservierung vor Sendestart. Nach sicher gemessenem TX abrechnen. Bei sicherem Nicht-Senden freigeben. Bei unklarem Ausgang mindestens die konservativ reservierte Dauer berechnen. Passt ein kürzerer Auftrag in das Restbudget, darf er einen vorübergehend blockierten Auftrag überholen. Die Fairnessregel schützt lange Aufträge vor dauerhaftem Überholen.
- Für den deutschen SRD-Duty-Cycle-Betriebsfall ein rollierendes Zeitfenster nachweisen. Grenzübertritte von TX-Intervallen korrekt erfassen oder konservativ überschätzen. Ein volles Token-Bucket mit Nachfüllen ist kein Nachweis für dieses Fenster. Die Deadline des jeweiligen Auftrags oder das Airtime-Fenster bestimmt, ob Aufschub oder Abweisung möglich ist.
- Bei Reset und Stromverlust die SEND-Admission geschlossen halten, bis konservativ wiederhergestellte Reservierungen und Zeitbasis verfügbar sind oder das relevante Beobachtungsfenster ohne weitere Aussendung verstrichen ist. Wechsel von Frequenzprofil, Betriebsprofil, Benutzer oder Uhr darf Restschuld des alten Beobachtungsbands nicht löschen. Persistenzformat und Speicher-/Boot-Komfort sind offen. [Regulierung und Airtime-Befunde](../Evaluierung/README.md#srd-und-amateurfunk-in-deutschland)

### Hardwareunabhängiger Stand in Phase 2

Der C99-Kern nimmt bis zu vier Aufträge je Protokoll an. Je ein Platz ist Kontrollframes vorbehalten. Daten- und Admin-Aufträge teilen sich die übrigen Plätze ihres Protokolls. Annahme kopiert bis zu 255 B. Der Executor besitzt CAD und TX über einen exklusiven Treiber-Claim. Pro Chip muss der Adapter diesen Claim genau einmal vergeben. Der Executor liefert vorgerückte monotone Mikrosekunden und serialisiert Aufrufe und Treiberereignisse. Asynchrone Ereignisse verwenden ein Token je CAD-/TX-Versuch, das auch beim Software-Reset erhalten bleibt. Ein neuer Prozess verwirft die Ereignisquelle der vorherigen Instanz.

Der Scheduler betrachtet fällige Aufträge und wählt pro Protokoll und Klasse den ältesten passenden Auftrag. Bei konkurrierenden Protokollen innerhalb derselben Klasse gleicht er ihre Airtime aus. Bestätigtes TX zählt mit gemessener Airtime, soweit verfügbar, sonst mit der Reservierung. Ein erfolgloser Zugriff verbraucht für die Auswahl einen Turn zum Reservierungswert. Die Airtime-Abrechnung ist davon unabhängig. Bei verfügbaren Datenaufträgen bevorzugt der Scheduler Kontrolle für bis zu zwei Versuche in Folge. Ein budgetbedingt zu langer, regulär ausgewählter Auftrag darf bis zu zwei passende Aufträge vorbeilassen. Bleibt er danach ausgewählt, wartet der Scheduler auf sein Budget oder seine Deadline. CAD-busy löst einen zeitlich begrenzten Backoff aus. Ein einziger Aufruf startet höchstens einen CAD-Versuch. Nach Abschluss kann der Executor Ergebnisse abholen und anschließend erneut planen. [Host-Testgrenze](TEST_STRATEGY.md#fairness-und-airtime-prüfung-im-fake-radio)

Vor `begin_tx` prüft der Executor den aktuellen RX-Zustand, die Deadline und die Airtime-Admission erneut. Der Treiber schätzt die konservative Obergrenze für das konfigurierte Profil und muss diese Modulationsdauer auch bei fehlendem Callback einhalten. Bei Erfolg liefert das Ergebnis den am Radio beobachteten TX-Endzeitpunkt getrennt von der Callback-Zustellzeit. Nur dieses bestätigte Ende eignet sich als Bezugspunkt für AX.25-T1. Sicher ausgebliebene Aussendung kostet null. Bei Abbruch, verlorenem Callback oder unklarem Startausgang wird einmalig die ganze Reservierung gebucht. Ist Funkruhe nicht nachweisbar, bleibt die Admission gesperrt. Beim Verbindungsabbruch kann der Executor die Aufträge des Besitzers beenden und deren Ergebnisse unabhängig von der Hostverbindung abräumen. Ein Ergebnis belegt seinen begrenzten Platz bis zur Abholung. Ein Stromverlust beendet die flüchtige Auftragssitzung.

Je Beobachtungsband gibt es 64 Zeitabschnitte. Volle Dauer wird zum Abschluss beziehungsweise zur bestätigten Funkruhe in den aktuellen Abschnitt gebucht. Mit `b = ceil(Fenster / 63)` in µs bleibt ein Abschnitt erhalten, solange seine Epochendifferenz höchstens `ceil(Fenster / b)` beträgt. Damit zählt jeder Anteil, der in ein Fenster ab dem nächsten Sendestart fallen kann. Eine Buchung entfällt erst nach konservativ bestimmtem Ablauf des gesamten Abschnitts. Die mögliche zusätzliche Haltezeit beträgt weniger als zwei Abschnitte. Vor Sendestart muss die Summe dieser Buchungen plus vollständiger Reservierung höchstens die Obergrenze erreichen. Solange eine Reservierung aktiv ist, kann der Executor keine zweite erteilen. Profil- und Betriebsmoduswechsel behalten beide Bandkonten. Identische Beobachtungsbänder müssen im Adapter stets demselben Konto zugeordnet werden. Boot und Software-Reset verwenden den konservativen Neustartpfad mit einer Sperre von einem vollen Beobachtungsfenster des jeweiligen Bands ab bestätigter Funkruhe. Bei ungültiger Uhr oder Treiberfehler bleibt TX bis zur erfolgreichen Wiederherstellung gesperrt.

Der Hostkern modelliert RX-Busy und CAD über den Fake-Treiber. Der Zephyr-Adapter mit IRQ-Zeitstempel, PHY-geprüfter RX-Übergabe, Konfigurationsbesitz und Sicherung gegen weitere Sendepfade steht aus. [Nächster Wiedereinstieg](../PROJECT_STATUS.md#wiedereinstieg) · [API](../include/zephpacket/radio.h)

## Betriebsfreigabe

Die erste Mischbetriebsfreigabe gilt für ein konkret freigegebenes Funkprofil und die geprüften Peer-Versionen. Für deutschen SRD-Betrieb das zutreffende Beobachtungsband und seine Bedingungen in der BNetzA-Zuteilung prüfen. Das bisher betrachtete Band Nr. 54 lässt als Duty-Cycle-Variante 10 % pro fortlaufender Stunde zu. Das ist eine Obergrenze für das gesamte Gerät. Profil und Antenne müssen auch ERP, Frequenzabweichung und die belegte Bandbreite einhalten. Bei 869,618 MHz mit 62,5 kHz BW liegt die obere nominale Bandkante nur 750 Hz unterhalb 869,65 MHz. Der Amateurfunkdienst ist ein eigenes Betriebsprofil mit gesonderten Frequenz-, Zulassungs- und Inhaltsbedingungen. [BNetzA Vfg. 91/2025](https://www.bundesnetzagentur.de/DE/Fachthemen/Telekommunikation/Frequenzen/Allgemeinzuteilungen/_DL/vfg91_2025.pdf?__blob=publicationFile&v=3) · [Regulatorische Einordnung der Evaluierung](../Evaluierung/README.md#srd-und-amateurfunk-in-deutschland)

## Build- und Betriebsprofile

Builds kombinieren drei unabhängig konfigurierte Dimensionen. Devicetree beschreibt die tatsächlich vorhandene Hardware. Kconfig und Buildsystem validieren die Kombination gegen Board und Rolle.

| Dimension | Konfiguration |
| --- | --- |
| Funkprotokoll | MeshCore, AX.25 oder beide. Nur aktivierte Protokollmodule und passende Dienste werden eingebunden. |
| Geräterolle | Companion, Repeater/Digipeater oder passiver Observer. Die Rolle legt Weiterleitung, lokale Dienste und TX-Fähigkeit fest. |
| Hosttransport | BLE, Wi-Fi/TCP und USB/Serial als getrennte Optionen. Boardfähigkeiten und benötigte Dienste bestimmen erlaubte Kombinationen. Die Optionsnamen werden beim späteren Firmware-Aufbau festgelegt. |

| Basisprofil | Aktive Funktionsmodule |
| --- | --- |
| MeshCore-only Companion | MeshCore Companion und Administration |
| AX.25-only Companion | AX.25 Codec, KISS oder WA8DED/L2 und Administration |
| Dual-Protokoll-Companion | MeshCore Companion plus AX.25-Dienst mit eindeutigem L2-Eigentümer |
| MeshCore-only Repeater | Bestehende MeshCore-Weiterleitung und Administration |
| AX.25-only Digipeater | AX.25 Codec und Digi-Regeln, administrierbar |
| Dual-Protokoll-Repeater | Beide Weiterleitungspfade und Administration |
| Multiprotokoll-Observer, später | Empfang und Telemetrie. Das Build-Profil bietet keine RF-TX-Funktion. |

Die primären Heltec-V3-Ziele sind **Dual-Companion mit BLE** und **Dual-Companion mit Wi-Fi**. Bei BLE laufen MeshCore Companion und der gewählte AX.25-Dienst gleichzeitig über eindeutig getrennte GATT-Dienste. Bei Wi-Fi/TCP sind beide gleichzeitig über getrennte Endpunkte erreichbar. USB/Serial kann entsprechend Boardrevision und Portzuordnung hinzukommen. Der jeweils ungenutzte BLE- oder Wi-Fi-Stack bleibt in Kconfig aus und wird nicht gelinkt. Die Abnahme prüft aufgelöste Kconfig, Linker-Map und den gleichzeitigen Zugriff je Haupttransport.

Ein Dual-Companion mit BLE plus Wi-Fi bleibt ein optionales Buildprofil außerhalb der verpflichtenden Entwicklung und Abnahme. Qualifikation erst nach vollständiger Integration beider Funkprotokolle und nachgewiesenen RAM-, Flash-, Heap- und Stackreserven unter gleichzeitiger Last. MeshCore-Kontaktlimits, AX.25-Funktionsumfang und betriebliche Stabilitätsreserven sind Abnahmegrenzen. [Buildmatrix und Ressourcenbudget](RESOURCE_BUDGET.md#heltec-v3-buildmatrix)

Kconfig setzt außerdem Dienste und Ressourcenobergrenzen. Laufzeitumschaltung ist in dafür gebauten Images vorgesehen. Eine Umschaltung beendet oder verwirft betroffene Sitzungen und Aufträge mit nachvollziehbarem Ergebnis, lässt laufende Operationen definiert abschließen und behält das Airtime-Konto. AX.25-only erzeugt keine MeshCore-Adverts oder ACKs. MeshCore-only erzeugt keine AX.25-Weiterleitung oder Antwort. Dual nutzt ein gemeinsames, explizit qualifiziertes Funkprofil. Sendeseite und Empfänger stimmen Frequenz, BW, SF, CR, Sync, Header, PHY-CRC und IQ ab. Präambel und RX-Duty-Cycle müssen je Empfangsrichtung praktisch zusammenpassen.

## Passive Diagnose

Ab Phase 2 ein begrenztes internes Ereignisschema vorsehen. Felder sind Beobachter, Zeitbasis, Profil, Richtung, Klassifikation, Längen, vorhandene HF-Metadaten und Airtime-Quelle. TX enthält den tatsächlichen Ausgang. Rohbytes, RSSI/SNR und geschätzte vs. gemessene Airtime getrennt ausweisen. Bei Rückstau Diagnoseereignisse zählen und verwerfen. Ein späterer Observer oder OnAir-Adapter kann diese Ereignisse lesen. Eine einzelne Beobachtungsstelle erlaubt keine vollständige Aussage über Paketverluste oder AX.25-Sitzungen. [Teststrategie](TEST_STRATEGY.md) · [Routing-Messdaten](ROUTING.md#messdaten-und-routingmetrik)
