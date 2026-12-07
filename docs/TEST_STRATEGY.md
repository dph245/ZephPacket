# Test- und Abnahmestrategie

## Nachweise und Grenzen

| Ebene | Nachweis |
| --- | --- |
| Native Hosttests | Deterministische Uhr, feste Seeds und unabhängige Bytevektoren für gültige/ungültige Fälle. Native Compiler mit ASan/UBSan, soweit verfügbar. Nicht ausgeführte Sanitizer explizit dokumentieren. |
| Zephyr-Integration | Isolierte Baseline und Kandidat. Resolved Manifest, Toolchain, Buildoptionen, Boardrevision, Linker-Map und Testlauf speichern. Boardmanifest, vorhandene ZInkCore-Suite und Firmware-Layout nach Baseline erneut prüfen. |
| Simuliertes Radio | Fake-Radio zeichnet jeden TX-Antrag und physischen TX-Start auf. Deterministische Störungen für TX-Completion, CAD, RX und Reset. Unabhängiger Airtime-Historienprüfer berechnet Maximum jedes gleitenden Fensters. |
| Geräte- und Clienttests | Nur freigegebene Hardware und Anwendungen. Binäre Mitschnitte, Version, Transport, Profil und Richtung dokumentieren. Qualifikationsstand pro Board, Rolle und Transport ausweisen. |
| HF und Betrieb | Separate Freigabe vor jeder Aussendung. Erst abgeschirmt oder leitungsgebunden, danach kontrollierter Pilot mit dokumentierter Funkkonfiguration und gesetzlichen Grenzen. Offline-Replay und SDR-Beobachtung sind eigene Nachweise. |

Eine bestandene Phase dokumentiert Commit, Testbefehl, Ergebnis pro Gruppe, Rohbelege, Abweichungen, Restaufgaben und Entscheidung. Statuswerte sind **geplant**, **in Arbeit**, **in Abnahme**, **abgenommen** oder **blockiert**. Historische Nachweise mit Fremd-Firmware werden nicht als erfolgreiche ZephPacket-Abnahme gewertet.

## Frame- und Legacy-Matrix

| Eingang | Positive und negative Fälle | Geforderter Ausgang |
| --- | --- | --- |
| Reguläre AX.25-Frames | UI, I, S, U, P/F, SSID 0/15, C/H, maximaler Via-Pfad, FCS und Grenzlängen. Für Modulo 8 alle Sequenzwerte einschließlich Wraparound. | Bitgenauer Decode/Encode im aktiven Profil und eine AX.25-Zustellung. |
| Defekte Bytes | Falsche FCS, PHY-Fehler, ungerade Rufzeichenbytes, ungültiges Padding, Endbit-Verstöße, fehlende Control-/PID-Bytes, Überlänge, fremde Versionen oder Typen. | Gezählt, keine aktive Zustellung und kein TX. Ausnahmefälle für Legacy bleiben dokumentiert und ändern den Default nicht stillschweigend. |
| Reguläre MeshCore-Frames | Direct/Flood/Transport, 1-/2-/3-Byte-Hashes, ACK, Advert, Group, TRACE und CONTROL. | Gegen Baseline identische Bytes, erlaubte Nebenwirkungen und App-Verhalten, genau eine richtige Zustellung. |
| Fremdframes an Legacy-Peers | ZephPacket-AX.25 an ungeänderte MeshCore-Companions/Repeater, MeshCore an unveränderte AXLoRaTNC-Geräte in KISS, DED, Digi und mit APRS-Auto-ACK. FCS-Treffer und mehrdeutige Klassifikation mit Offline-Daten prüfen. | Erfassung inhaltlich trennen in PHY-RX, Host-Ausgabe, geplante Antwort und beobachtete Aussendung. Jede unerwartete Host-Ausgabe, Antwort oder Weiterleitung bleibt als Befund der jeweiligen geprüften Kombination offen. |

Mindestens 36 alphanumerische Startzeichen wie in der Evaluierung abdecken, mit unabhängig erzeugten ZephPacket-Golden-Vektoren. Mit FCS-Kollisionen im Testkorpus keinen zufälligen PHY-Effekt vortäuschen. Manipulierte Testframes nur im Offline-Harness oder ausdrücklich autorisierten Labormodus prüfen.

## Funkplanung, Belastung und Ausfälle

Vergleiche MeshCore-only und Dual bei gleicher Funk-/Verkehrskonfiguration. Simuliere mindestens leeren und dauerhaft ausgelasteten Kanal, dauerhaft volle Peer-Queue, gleichzeitigen Host-Disconnect, zu späten oder doppelten TX-Callback, CAD-busy, laufenden RX, Stromverlust rund um Budgetbuchung und Uhren-/Profilwechsel. Nach Reboot und unsicherem TX zählt dem Prüfer die konservative Airtime. Prüfe, dass Budgetverletzungen und direkte TX-Bypässe jeweils null bleiben. Fehlerszenarien erfordern für jeden angenommenen Auftrag höchstens einen tatsächlichen Start und genau einen Terminalstatus. AX.25-Retries sind neue, eindeutig referenzierte Aufträge.

Für RF-Koexistenz pro SX1262- und LR1110-Board die 8- und 32-Symbol-Präambel im jeweils abgestimmten Profil in beide Richtungen prüfen. Continuous RX ist Ausgangspunkt. RX-Duty erst nach separat bestandener Messung freigeben. Messgrößen sind Zustellungen gegenüber gesendeten Versuchen, CAD-/Queue-/Budgetwartezeit, p50/p95/p99-Latenzen, echte Airtime, Link-RTT, ACK-/Retry-Raten, Forwarding, RSSI/SNR und Energie. Lastdauer, Zahl der Wiederholungen und Akzeptanzschwellen vor dem Versuch festschreiben. Keine beobachtete Abweichung ist zunächst ein endliches Versuchsergebnis. [Ausgangsbefund und RF-Matrix](../Evaluierung/abnahme.md)

### Fairness und Airtime-Prüfung im Fake-Radio

Die Phase-2-Hostgrenze für den freien Kanal beträgt 65 µs virtuelle Zeit zwischen Starts eines durchgehend bereiten Stroms. Der Test hält Daten und Kontrolle beider Protokolle verfügbar, verwendet gemessene Dauern von 1, 2, 2 und 5 µs bei Reservierungen bis 9 µs und lässt CAD ohne Zeitfortschritt abschließen. Unter Budgetdruck prüft ein separater Fall, dass ein langer Auftrag höchstens zweimal überholt wird, solange er der bevorzugte Auftrag bleibt. Die spätere Bediengrenze für echte Profile hängt von Modulationsdauer, CAD-Zeit, RX und verfügbarer Airtime ab.

Die Referenz summiert die exakten Überlappungen der Fake-RF-Intervalle an allen Start- und Endpunkten sowie deren Verschiebungen um eine Fensterlänge. Ein absichtlich verletzender Grenzfall prüft, dass ein Überschreiten über zwei gleich ausgerichtete Blöcke erkannt wird. Eine zweite, lineare Historie prüft bei jedem Start, ob die neue volle Reservierung zusammen mit konservativen Buchungen aus dem laufenden Fenster unter dem Limit bleibt. Diese Prüfungen greifen weder auf die Manager-Historie noch auf seine Abschnittsberechnung zu. [Testquelltext](../tests/radio/test_radio.c)

Die Review-Regressionen variieren den physischen Start um die exklusive Deadline, prüfen einen rechtzeitig erfassten Abschluss bei verzögerter Verarbeitung und tauschen die Protokolle beim Kontrollvorrang unter Budgetdruck. Der Budgetfall umfasst einen zu großen Kontrollframe, einen ohne Frist, den frühesten passenden Kontrollframe, einen weiteren wartenden Kontrollframe und das Wiederanlaufen des langen Datenauftrags nach ausreichend freiem Budget. Konfigurationsfehler werden beim Initialisieren, beim Profilwechsel nach simulierter Teilkonfiguration und beim Reset mit aktivem und wartendem TX injiziert. Die Tests prüfen die Wiederfreigabe exakt ab Ablauf des Fensters nach bestätigter Funkruhe.

Die TX-Abschlussmatrix kombiniert Timeout, Disconnect des Eigentümers und eines anderen Hosts, erfolgreichen und fehlgeschlagenen Reset sowie Profilwechselversuch während TX mit acht Treiberbefunden. Sie prüft Terminalstatus, Zeitstempel, gemessene und gebuchte Airtime, Anzahl der Funkstoppversuche und Fehlerzustand. Weitere Fälle prüfen einen erfassten Negativbeleg bei unsicherer Startrückgabe und ausstehende TX-Ergebnisse beim Uhrenrücksprung sowie beim expliziten Wechsel auf eine numerisch höhere Zeitbasis. Der CAD-Budgettest prüft die exklusive Frist bei Mindest- und verfügbarer Höchstdauer, den ersten zulässigen Tick und die einmalige Zusatzchance mit vertauschten Protokollrollen.

Die dauerhaften Regressionen zu `564fc4c` prüfen TX_DONE nach dem Executor-Sample bei Disconnect und Reset (1007/1008 µs) sowie TX_NO_RF nach Dispatch und vor der unsicheren Startrückgabe (1000/1001 µs). Eine zusätzliche Matrix prüft 80 Kombinationen aus fünf Stoppgründen, vier Erfassungs-/Übergabereihenfolgen, zwei Belegarten und erfolgreicher oder fehlgeschlagener Funkruhe. Der Fake liefert Befunde am Eintritt, während des Stopps oder beim Übernehmen einer bereits erfassten IRQ-Meldung nach dem Funkstopp. Ein fehlender Befund und die verspätete Meldung nach Tokenabschluss sind ebenfalls abgedeckt. Die Tests prüfen außerdem den Übergang von einer regulär abgeholten unsicheren Meldung zu einem gültigen Abschluss beim Stopp und die Isolation gegenüber einem späteren Token.

### TX-Stopp auf SX1262 und LR1110

Der Hosttest belegt die Entscheidung des Managers, wenn der Adapter die Transaktion erfüllt. Beide Chipfamilien bieten die Bausteine für einen Adapter. Die Datenblätter liefern Anhaltspunkte für Modus, BUSY und IRQ-Flags. Die genaue Reihenfolge an der Kante zwischen natürlichem TX-Ende und erzwungenem Standby ist auf der jeweiligen Chip-/Firmwareversion zu belegen.

| Chip | Verfügbare Bausteine und Grenze |
| --- | --- |
| SX1262 | `SetStandby`, `GetStatus`, getrennte `GetIrqStatus`/`ClearIrqStatus` sowie DIO-Zuordnung für TX_DONE und Timeout ermöglichen eine Modusprüfung und die getrennte Übernahme von IRQ-Befunden. Die BUSY-Leitung zeigt die Befehlsbereitschaft an. Die Beziehung zwischen DIO-Kante, letztem Symbol und PA-Abregelung ist gesondert nachzuweisen. [Semtech DS.SX1261-2.W.APP Rev. 2.2, §§ 8.3.1, 9.9, 13.1–13.3 und 13.6.1](https://w2.electrodragon.com/Chip-dat/SemTech-dat/SX1262-dat/DS_SX1261_2%20V2-2.pdf) |
| LR1110 | `SetStandby`, BUSY, Statusfelder und DIO-IRQ bieten vergleichbare Bausteine. `GetStatus` liefert Modus, Befehlsstatus und IRQ-Bits und verbraucht dabei das Resetstatusfeld. `ClearIrq` ist ein eigener Befehl. Nach TX_DONE oder Timeout ist der Rückfallmodus konfigurierbar. Der Adapter muss Resetstatus, SPI-Fehler, IRQ-Bits und tatsächlichen Modus getrennt behandeln. [Semtech UM.LR1110.W.APP Rev. 2.2, §§ 2.2, 3.4–3.5, 4.1 und 7.2.3](https://manualzz.com/doc/89606222/semtech-lr1110-lora%C2%AE-transceiver-user-manual) |

Ansatz für beide Adapter: einen einzigen Besitzer für SPI/Chip-Zustand und eine synchronisierte, tokengebundene Capture-Ablage vorsehen. Neue und aufgeschobene Trigger zuerst sperren und gegebenenfalls laufende SPI-Übergaben einordnen. DIO-Erfassung und IRQ-Zuordnung bleiben bis zur Übergabe des Befunds an den Tokenabschluss wirksam. IRQ-Löschung und Reset erst nach Sicherung erfasster Evidenz zulassen. Einen zwischen IRQ-Lesen und Standby möglichen Abschluss muss der Adapter bis zum synchronisierten Tokenabschluss übernehmen können. Mehrere SPI-Abfragen oder ein CPU-Lock allein begrenzen dieses Hardware-Rennen nicht. Wenn der aktive Abbruch die Erfassung am Übergang nicht beweisbar erhält, kommt ein begrenztes Auslaufen über den qualifizierten Hardware-Timeout mit anschließend bestätigter Funkruhe in Frage. Bei uneindeutiger Evidenz gilt `UNKNOWN`, bei unbestätigter Funkruhe bleibt TX gesperrt.

Der ZInkCore-Pin `015f9ce` liefert Anknüpfungspunkte. `LoRaRadio.cpp` verarbeitet TX über ein Poll-Signal. Beim LR1110 sind Standby und IRQ-Lesen/-Löschen in `lr11xx_lora.c` getrennte Operationen. Die bestehenden Treiberpfade belegen den neuen Tokenabschluss und die Zeitstempelqualität noch nicht.

Für die spätere Geräteprüfung je Board und Chip-Firmware Trace von SPI/CS, BUSY, DIO, Token-/Capture-Übergabe, Standby-/Reset-Bestätigung und RF-Hüllkurve erfassen. Natürliches Ende unmittelbar vor, während und nach dem Stoppschritt sowie Stopp vor TX-Trigger und nach möglichem RF-Start prüfen. Fehler beim Trigger, verzögerte IRQ-Verarbeitung, fehlender IRQ, Stoppfehler, Reset und alten IRQ beim nächsten Token einbeziehen. Der Trace muss die ursprüngliche physische Endzeit, das Ende aller RF und die eindeutige Zuordnung des IRQ zum Token belegen. Ein sicher vor dem irreversiblen Trigger verhinderter Start ist ein möglicher Nachweis für `NO_RF`. Ein negatives IRQ-Register, BUSY-low oder bestätigtes Standby allein reicht dafür nicht.

### IRQ-Weckpfad in Zephyr

Für SX1262 und LR1110 die konfigurierte Zeitquelle, Timer-Rundung auf Zephyr-Ticks und den tatsächlichen Weckpfad bis zum Radio-Executor belegen. Ein Trace muss Dispatch, inklusive IRQ-Grenze, gegebenenfalls IRQ-Erfassung und Veröffentlichung, Timer-Weckung, Executor-Aufruf, synchronisierten Tokenabschluss und Terminalergebnis getrennt zeigen. Drei Fälle sind verpflichtend:

1. Der Timer weckt den Executor zuerst an der Grenze. Die Entscheidung bleibt offen.
2. Der IRQ wird am letzten zulässigen Tick erfasst. Der spätere Executor-Poll übernimmt das physische TX-Ende auch ohne IRQ-Benachrichtigung.
3. Der IRQ fehlt. Der konfigurierte Weckpfad löst einen weiteren Executor-Poll strikt nach der Grenze aus und der Manager meldet einmalig Timeout mit voller Reservierung.

Der Fake-Radio-Test prüft die Aufrufreihenfolge und einen um einen Tick verspäteten IRQ. Der Zephyr-Nachweis muss zeigen, dass der konkrete Timer und Weckpfad den Post-Grenz-Poll unter der vorgesehenen Zephyr-Tickauflösung auslösen. [Treibervertrag](../include/zephpacket/radio.h)

## Anwendungen und Transporte

- **MeshCore:** vorhandene Companion-App mit denselben Kernabläufen über BLE, USB und auf Heltec separat über Wi-Fi. Connect, Subscribe, Nachrichten, Kontakte, Einstellungen, Disconnect, Neustart und gleichzeitiger AX.25-Verkehr. Repeater-Regressionsfälle prüfen gültiges Routing und unveränderte Firmware-Gegenstellen.
- **KISS:** LinBPQ/BPQ32 über USB und TCP, BLE mit eindeutig benanntem Testclient oder Adapter. Framing über fragmentierte Streams, Escape, falsche Befehle, Queue-overflow, lange Pausen und Umschaltung. LinFBB über dokumentierten externen KISS-/BPQ-Pfad integrieren, mindestens eine Nachricht über erfolgreichen Connect in beide Richtungen.
- **WA8DED/XPacket:** direkte COM-Verbindung mit festgeschriebener XPacket-Version, Initialisierung, Polling, Speichern/Neustart, Connect, binäre Nutzdaten in beide Richtungen, Disconnect, Rx-/Host-Reconnect und unterbrochene Gegenstelle. Anschluss optionaler Bridges separat bewerten.
- **Gleichzeitigkeit:** je belegter Kombination mindestens einen vollständigen MeshCore-Ablauf parallel zu AX.25-Datenverkehr, danach Verbindung und Besitzwechsel. Ein AX.25-Rufzeichen erzeugt pro Paket höchstens die zum aktiven L2 gehörige Antwort. FCS, Protokollbytes und Fehlergrenzen bleiben auch unter Transport-Backpressure erhalten.

**Heltec V3.** Die Pflichtmatrix enthält einen Dual-Companion mit BLE und einen mit Wi-Fi. In beiden Builds gleichzeitig über den gewählten Transport MeshCore Companion und den aktiven AX.25-Dienst ausüben. Die aufgelöste Kconfig und Linker-Map müssen den Ausschluss des jeweils anderen drahtlosen Stacks belegen. USB/Serial wird je Hardware separat geprüft. Der kombinierte Build erhält erst bei vollständiger Protokollintegration und gemessenen RAM-, Flash-, Heap- und Stackreserven eine optionale Abnahme. [Heltec-Buildmatrix](RESOURCE_BUDGET.md#heltec-v3-buildmatrix)
