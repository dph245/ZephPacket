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

## Offline-Kandidaten reproduzieren

Linux x86_64, Host-GCC 14.2.0, Python 3.13.5, West 1.5.0, CMake 3.31.6, Ninja 1.12.1. Die Targets verwenden Zephyr SDK 1.0.1 mit Arm- und Xtensa-GCC 14.3.0. `ZEPHYR_SDK_INSTALL_DIR` zeigt für die vollständige Matrix auf ein SDK mit beiden Compilern. Bei getrennten Installationen kann `build-candidates.sh` auf `m1`, `t1000`, `heltec-ble` oder `heltec-wifi` begrenzt werden. Der Cache ist die [reproduzierte Baseline 0A](baseline/README.md) mit `modules-used.tsv` und dem SHA-256-Inventar der Espressif-Blobs. Die Vorbereitung validiert Modul-Pins, legt isolierte Checkouts an und kopiert geprüfte Blobs. Die Buildskripte ändern nur den so erzeugten West-Baum. Der Heltec-Build verwendet MCUboot-Sysbuild und die zwei passenden Transportfragmente.

```bash
repo=$PWD
candidate=$(integration/zephyr/prepare-candidates.sh /path/to/ZInkCore /path/to/0A-West)
export ZEPHYR_SDK_INSTALL_DIR=/path/to/sdk-1.0.1-with-arm-and-esp32s3
CMAKE_BUILD_PARALLEL_LEVEL=5 integration/zephyr/build-candidates.sh "$candidate"
(cd "$candidate" && sha256sum -c "$repo/docs/phase2-zephyr/rx-artifacts.sha256")
```

`rx-artifacts.sha256` protokolliert die Images der RX-Nachprüfung. `artifacts.sha256` hält die Images des ersten Review-Laufs fest. Die Hashprüfung vergleicht exakte Artefakte. Beide M1-Binärdateien waren nach erneutem Pristine-Build im selben Arbeitsbereich bytegleich. Ein unabhängiger Kaltbuild auf einem zweiten Host und Gleichheit über wechselnde Buildpfade gehören zur Reproduktion durch den Reviewer. Die vollständigen Logs, Maps, Devicetrees und aufgelösten Kconfig-Dateien liegen im erzeugten West-Arbeitsbereich.

```bash
cmake -S . -B /tmp/zp-integration-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zp-integration-release
ctest --test-dir /tmp/zp-integration-release -V
cmake -S . -B /tmp/zp-integration-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zp-integration-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zp-integration-asan --output-on-failure
cmake -S . -B /tmp/zp-integration-library -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS=-Werror -DBUILD_TESTING=OFF
cmake --build /tmp/zp-integration-library

(
  cd "$candidate"
  export ZEPHYR_TOOLCHAIN_VARIANT=host
  for profile in OFF ON; do
    west build -p always -b native_sim/native/64 -d "zp-sim-$profile" \
      "$repo/integration/zephyr/tests" -- -DZP_DUAL_PASSIVE="$profile"
    timeout 20 "zp-sim-$profile/zephyr/zephyr.exe"
  done
)
```

Beide Hostkonfigurationen bestanden 6/6 CTest, jeweils ohne Überspringung. LeakSanitizer war deaktiviert. Der eigenständige Bibliotheksbuild bestand. Der Zephyr-Simulator bestand 6/6 je Profil ohne Überspringung. Gemessene Simulator-Weckzeiten waren 15.200 µs bei einer Grenze von 15.100 µs (IRQ auf der Grenze) und 74.900 µs bei einer Grenze von 74.800 µs (kein IRQ). Beide RX-Profile liefen mit demselben Korpus. Eine nachgebildete IRQ-Erfassung im tatsächlichen Kernel-Timer-ISR belegt die Sichtbarkeit eines Befunds auf der inklusiven Grenze trotz verspätetem Executor. Der Executor wacht ohne diesen IRQ strikt nach der Grenze auf. Ein später IRQ bleibt ohne Entlastung des Airtime-Budgets. Die Stoppfälle prüfen positiven NO_RF-Befund vor synthetischem Trigger, verspätetes Token und erhaltenen Abschluss trotz nicht bestätigter Ruhe. Die Tests aus dem freigegebenen Kern prüfen weitere Stoppreihenfolgen, Zeitdomänenwechsel, Wartezeiten und Intervallrechnung.

Für MeshCore den ZInkCore-Pin per `git archive` in ein separates temporäres Verzeichnis entpacken und dort `python3 zephcore/scripts/board_manifest.py check` und `python3 tests/run.py run` ausführen. Im Baseline-Arbeitsbereich beide Hashlisten mit `sha256sum -c` prüfen. Ergebnis 47/47 Manifeste, 268/268 Hosttests und 12/12 gespeicherte Image-Hashes. Der Klassifikations-Replay umfasst das synthetische 1B-Korpus und positive AX.25-Eingaben. In beiden Offline-Profilen gelangen ausschließlich eindeutige MeshCore-Payloads zum MeshCore-Pfad. Die 23 MeshCore-TX-Vektoren sind im unveränderten Hosttest byte- und zeitgleich. Companion-Verhalten, CAD-TX und MeshCore-TX-Zeitplanung auf Geräten stehen zur Abnahme aus.

## Nachprüfung der MeshCore-RX-Kompatibilität

Gegenstand ist der P2 aus der unabhängigen Review zu `f71cfa0950cd61883e2b7c0e63fb6513820384af`. Der Kontrollvektor `2e 00 a0 01` gehört dauerhaft zum synthetischen Korpus `v1b.2`. Der Quellvergleich der Baseline-Pfade steht in [ADR 0007](adr/0007-phase2-meshcore-rx.md).

```bash
integration/zephyr/test-rx-baseline.sh /path/to/ZInkCore
(cd "$candidate" && sha256sum -c "$repo/docs/phase2-zephyr/rx-artifacts.sha256")
```

Der erste Befehl erzeugt ein temporäres Archiv des Pins und ergänzt nur dessen Host-Testdefinition. Er führt die 268 originalen Fälle und zwei Replay-Fälle aus. Der originale Dispatcher und Mesh-Kern erhalten je 289 MeshCore-Frames, einmal direkt und einmal über dieselbe RX-Klassifikations- und Kopierfunktion, die MeshCore-only und Dual verwenden. Der Replay prüft Bytes, Reihenfolge, einmalige Verarbeitung je Eingang, RSSI/SNR und die CONTROL- und RAW-Callback-Payloads. Er umfasst 33 positive Korpusfälle und alle 128 High-Bit-CONTROL-Werte je Direct und Transport-Direct. Im gefilterten Lauf werden AX.25 und reservierte MeshCore-Wiretypen zwischen gültige Frames eingestreut. Die Parse- und Callback-Beobachtungen sind Offline-Evidenz bis zum Mesh-Kern. Hosttransport-Pushs und Routing auf Geräten gehören zur späteren Abnahme.

Erneut ausführen wie unter [Offline-Kandidaten reproduzieren](#offline-kandidaten-reproduzieren). Release-CTest, ASan/UBSan-CTest, reiner Bibliotheksbuild, Baseline-Hostsuite, Boardmanifeste, Baseline-Hashes, beide `native_sim`-Profile und alle acht Companion-Builds. Der native Simulator prüft in beiden Profilen alle Korpusfälle auch ohne positive PHY-Evidenz und mit um ein Byte zu kleinem Zielpuffer. Beide Ablehnungen lassen den Ausgabepuffer unverändert. Die CTest-Suite prüft weiterhin alle 256 Startbytes, die AX.25-Golden-Vektoren und die drei ursprünglichen RX-Fuzz-Seeds zu je 100.000 Eingaben. Der synthetische MeshCore-TX-Hostvergleich deckt mit dem erweiterten Korpus 33 Vektoren ab. Linkerberichte und Hashes für die Nachprüfung stehen getrennt vom ersten Review-Lauf im [Nachweisverzeichnis](phase2-zephyr/).

Die Offline-Adapterentwicklung auf `codex/phase2-active-adapters` wurde mit simulierten SX1262- und LR1110-IRQ-Registern begonnen. Der Hosttest prüft insbesondere Timeout, Konflikte, fehlgeschlagene Registerlesung und LR1110-Reset. Die physische Startlatenz, Funkruhe, chipgebundene Capture-/Stoppreihenfolge, T1-Zeitquelle, Exklusivbesitz und Executor-Weckung erfordern die gerätespezifischen Nachweise unten. Die passive Korrektur ist freigegeben. Der nachfolgende Adapterstand und seine Geräteabnahme sind unten dokumentiert.

## Hardwareabnahme nach dem isolierten Review

Für die Abnahme nach separater Freigabe je ein dediziertes Heltec V3, M1 und T1000-E mit dokumentierter Board- und Chiprevision verwenden. Am T1000-E zusätzlich die LR1110-Firmwareversion erfassen. Eine passive Runde mit kontrolliertem Eingangssignal und nach Fehlerart markiertem Testkorpus beginnt vor aktiven Tests. Aktiver TX erfolgt erst nach Implementierung und Review des chipgebundenen Pfads in einem abgeschirmten oder leitungsgebundenen Messaufbau mit geeignetem Abschluss. Für jede Kombination Baseline und Kandidat aus demselben Pin und passendem Transport, beim Heltec getrennt BLE und Wi-Fi, gegenüberstellen.

| Messschritt | Abnahmekriterium |
| --- | --- |
| Passive RX-Matrix | Prüfsummenfehler, CRC-Bit aus, Lesefehler, Headerfehler, abgeschnittene, unbekannte und mehrdeutige Frames führen zu null Stackzustellungen und null TX. Eindeutige MeshCore-Pakete behalten Bytes, RSSI/SNR und Logs. Continuous RX und das vorhandene Duty-Profil getrennt prüfen. |
| Sendegrenze und CAD | SPI-CS, BUSY, DIO, RF-Hüllkurve und Tokenmarker mit gemeinsamer Zeitbasis erfassen. Je Profil Bandbreite, SF, Präambel, CAD-Symbole, Tickauflösung und Last festhalten. Starts unmittelbar vor, genau auf und nach der Frist prüfen. Nur die erste Kante darf senden. CAD-clear, CAD-busy und fehlender CAD-IRQ bei freiem und belegtem Kanal abdecken. `cad.ceiling` in der Baseline und späteren aktiven Variante mit demselben Funkprofil und Budget vergleichen. |
| Aktiver Stopp | TX-Ende unmittelbar vor, während und nach Stopp prüfen. SPI-/BUSY-Fehler, fehlenden IRQ, IRQ während Stopp, Reset und ein altes Token am Folgestart separat erzwingen. Gerätetrace muss zeigen, wann PA und RF tatsächlich enden. Bei nicht bestätigter Funkruhe bleibt die Admission gesperrt. NO_RF braucht einen nachweislich verhinderten physischen Trigger. Der geprüfte Endzeitpunkt bleibt der Bezug für T1. |
| Zephyr-Weckung | Unter normaler und hoher Last jeweils IRQ am letzten erlaubten Tick, verspäteten IRQ und fehlenden IRQ reproduzieren. Heltec mit 10.000 Ticks/s, nRF-Targets mit 32.768 Ticks/s prüfen. Letzter zulässiger Capture muss vor der Manager-Entscheidung sichtbar sein. Fehlt er, folgt genau ein Abschluss nach der Grenze mit voller Reservierung. |
| Betrieb und Ressourcen | Start mit unbekannter Airtime, Profilwechsel, Rückkehr aus Fehlern und administrative TX-Einstiege mit unabhängiger Intervallrechnung prüfen. Bei BLE-Meldungsverkehr bzw. Wi-Fi-Reconnect und vollen Kontaktlisten Heap-Tiefstand und Stack-Hochwasser messen. Wiederholungen und Belastungsfenster vorab pro Board festschreiben und zusammen mit Rohtraces und Revisionsdaten ablegen. |

Ein nicht qualifizierbarer Start-, Stopp-, Konfigurations- oder Zeitnachweis hält den physischen TX-Einstieg des betroffenen Kandidaten geschlossen. Die abschließende Geräte-, HF- und Anwenderabnahme bleibt offen.

## Offline-Abnahme der aktiven Adapter

Der Branch enthält die passive Freigabe `ab8f42d5e9d0664b9ac48f818db0044dc056a501` und `d2038b51afe7b3eb1cbc2120e18391a935ac513a`. Die Builds und Replays verwenden ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` sowie Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Host Linux x86_64, GCC 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0. Firmware mit Zephyr SDK 1.0.1 und Arm-/Xtensa-GCC 14.3.0.

```bash
cmake -S . -B /tmp/zp-p2-host-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zp-p2-host-release
ctest --test-dir /tmp/zp-p2-host-release -V

cmake -S . -B /tmp/zp-p2-host-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  '-DCMAKE_C_FLAGS=-Werror -fno-pie' -DCMAKE_EXE_LINKER_FLAGS=-no-pie -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zp-p2-host-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zp-p2-host-asan -V

cmake -S . -B /tmp/zp-p2-host-library -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_C_FLAGS=-Werror -DBUILD_TESTING=OFF
cmake --build /tmp/zp-p2-host-library

integration/zephyr/test-rx-baseline.sh /path/to/ZInkCore
repo=$PWD
candidate=$(integration/zephyr/prepare-candidates.sh /path/to/ZInkCore /path/to/0A-West)
ZEPHYR_SDK_INSTALL_DIR=/path/to/sdk-1.0.1 CMAKE_BUILD_PARALLEL_LEVEL=6 \
  SOURCE_DATE_EPOCH=1796601600 TZ=UTC \
  integration/zephyr/build-candidates.sh "$candidate"
(
  cd "$candidate"
  export ZEPHYR_TOOLCHAIN_VARIANT=host
  for profile in OFF ON; do
    west build -p always -b native_sim/native/64 -d "zp-p2-sim-$profile" \
      "$repo/integration/zephyr/tests" -- -DZP_DUAL_PASSIVE="$profile"
    timeout 25 "zp-p2-sim-$profile/zephyr/zephyr.exe"
  done
)
```

Der Matrixlauf verwendete den bereits präparierten isolierten West-Arbeitsbereich und Pristine-Build-Verzeichnisse. Auf einem separaten `git archive` des ZInkCore-Pins liefen `python3 zephcore/scripts/board_manifest.py check` und `CMAKE_BUILD_PARALLEL_LEVEL=4 python3 tests/run.py run`. Im unveränderten Baseline-0A-Arbeitsbereich liefen beide `sha256sum -c`-Prüfungen mit `docs/baseline/zinkcore-artifacts.sha256` und `docs/baseline/heltec-v3/artifacts.sha256`. Kein Host-/Simulatortest wurde übersprungen. LeakSanitizer war deaktiviert.

Für den zusätzlich instrumentierten Simulator denselben `west build`-Aufruf mit einem eigenen Build-Verzeichnis (`zp-p2-san-$profile`) und den CMake-Argumenten `-DCONFIG_ASAN=y -DCONFIG_UBSAN=y` verwenden. Ausführen mit `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 25 "zp-p2-san-$profile/zephyr/zephyr.exe"`. Ergebnis nach der P2-Korrektur 14/14 je Profil. Die passive Referenz `ab8f42d` wurde mit denselben beiden normalen Simulatorprofilen separat neu gebaut und besteht je Profil 6/6.

Für den gepaarten Heltec-Vergleich aus denselben Pristine-Builds des Adapterbranches pro Heltec-Profil die App, MCUboot und beide `.config`-Dateien sichern. Im West-Verzeichnis zuvor `sha256sum -c` gegen [das Review-Manifest](phase2-zephyr/active-review-artifacts.sha256) ausführen. Danach aus einem sauberen Checkout von `phase2-passive-reviewed` im selben West-Arbeitsbereich mit `SOURCE_DATE_EPOCH=1796601600 TZ=UTC` die beiden Aufrufe `integration/zephyr/build-candidates.sh "$candidate" heltec-ble` und `integration/zephyr/build-candidates.sh "$candidate" heltec-wifi` ausführen. App, MCUboot und beide Konfigurationen pro Profil mit `cmp` vergleichen.

Die acht Adapter-Simulatorfälle laufen für beide Chipmodelle und beide RX-Profile. Sie umfassen die Chipbefehle für CAD-only und phasenspezifisches DIO-Routing, die Mindest- und Höchstdauer für CAD, CAD-busy und fehlendes CAD-DIO, exklusiven TX-Start, einen blockierten und einen unsicheren Handoff, IRQ auf und nach der Grenze, fehlenden IRQ, IRQ während Standby auch bei Stoppfehler sowie fehlende RF-Endzeit, erzwungenen Zeitdomänenwechsel, SPI-/Modusfehler und konsumierten LR1110-Resetstatus. Ein altes Token und ein CAD-DIO mit demselben Token in der TX-Phase werden verworfen. Konfigurationsfehler und die anschließende Beobachtungssperre sind separat geprüft.

Die P2-Regressionen prüfen `ClearIrqStatus` bei 200, 6.900, 7.000 und 7.200 µs ab TX-Dispatch gegen eine exklusive Auftragsfrist von 7.000 µs. Bei unbestätigter Funkruhe werden Folgeaufträge abgewiesen. Erst erfolgreicher Reset und das anschließende Beobachtungsfenster geben die Admission wieder frei. Weitere Fehlerfälle decken CAD-Parameter, DIO-Routing in CAD und TX sowie das CAD-Startkommando ab. Beim CAD prüfen die Modelle Flanken direkt nach dem Kommando sowie vor, auf und nach der Mindestgrenze bei unterschiedlichen SPI-Zeiten. Zusätzlich laufen Befunde an der Executor-Obergrenze, verspätete Verarbeitung einer rechtzeitigen Flanke und die exklusive TX-Startfrist bei Gleichheit und 1 µs zusätzlichem Spielraum. Für den Negativlauf die neue `test_chip_adapter.c` in einen separaten Checkout von `d48edee` übernehmen und dort MeshCore-only auf `native_sim/native/64` bauen und starten. Beide Review-Regressionsfälle schlagen mit den alten Adapterquellen an, auch wenn der Negativlauf zuerst LR1110 prüft.

## Hardwareabnahme der aktiven Adapter

Der folgende Ablauf ist für dedizierte Prüfgeräte mit gesonderter Freigabe vorgesehen. Ergebnisdaten pro Boardrevision, Chip-/LR1110-Firmwareversion, Transport, Profil, Temperatur und Versorgung protokollieren. Für aktive Schritte einen abgeschirmten oder leitungsgebundenen Aufbau mit Abschluss, Dämpfung und unabhängigem RF-Detektor verwenden. Die acht aktuellen Images bleiben passive Kandidaten.

1. **Messkette kalibrieren.** SPI-CS/MOSI/MISO, BUSY, DIO, RF-Switch/PA, RF-Hüllkurve und GPIO-Marker des Executors auf eine gemeinsame Trace-Zeitbasis legen. Offset, Drift, Abtastrate und Messunsicherheit bestimmen. Für jede Board-/Transportkombination im fertigen Devicetree die IRQ-, SPI- und BUSY-Leitungen und die RF-Schaltlogik mit dem Schaltplan abgleichen.
2. **Geschlossenen Kandidaten prüfen.** RX-Korpus einschließlich CRC- und SPI-Fehler, Dauer-RX und RX-Duty-Cycle zuführen. Normale Sendewünsche, `cad.ceiling`, Diagnose, Testträger, Profilwechsel, Reconnect und Start mit unbekannter Airtime auslösen. Null RF, null physische TX-Kommandos und bytegleiche gültige MeshCore-RX-Zustellung fordern.
3. **Gerätebesitz prüfen.** Vor der aktiven Runde jeden SPI-/Konfigurationspfad der geplanten Gerätebindung enumerieren. Gleichzeitige RX-Rearm-, CAD-, Profilwechsel-, Reset- und administrative Requests einspeisen. Chip- und Konfigurationszugriffe müssen beim Executor serialisiert sein. BUSY-Timeout, SPI-Fehler und verlorenen LR1110-Status injizieren. Recovery muss bestätigte Funkruhe und das volle Beobachtungsfenster vor neuer Admission zeigen.
4. **CAD und Startgrenze bestimmen.** CAD-only am SPI-Protokoll und am RF-Detektor bestätigen. Freien und belegten Kanal, fehlenden CAD-IRQ, wiederholte Belegung, RX-Vorrang und `cad.ceiling` gegen den ZInkCore-Pin prüfen. Dispatch, tatsächliches RF-On und verbleibende Startlatenz am finalen Handoff über die freigegebenen PHY-Profile und Lastpunkte messen. Die Grenze konservativ begründen und Starts unmittelbar davor, auf ihr und danach prüfen. Auch der forcierte MeshCore-Pfad muss die gemeinsame Airtime- und Startgrenze erfüllen.
5. **Stopp und Negativbeleg prüfen.** Natürliches Ende unmittelbar vor, während und nach Standby, fehlgeschlagenen Stopp, Reset und verspäteten alten IRQ gezielt erzeugen. Einen vor Übergabe abgewehrten Handoff am SPI-/RF-Trace positiv belegen. Einen unklaren Handoff mit voller Reservierung erwarten. Befundübernahme und Bestätigung von Funkruhe als getrennte Ergebnisse auswerten. Den Zeitstempel für T1 gegen den letzten physisch belegten Teil der RF-Hüllkurve abgleichen und Zeitdomänenwechsel in bereits ausgegebenen T1-Bezügen prüfen.
6. **Weckung und Last prüfen.** Für Heltec 10.000 und nRF 32.768 Zephyr-Ticks/s unter normaler und hoher Last den letzten zulässigen IRQ, den ersten verspäteten IRQ und den Fall ohne IRQ reproduzieren. Dispatch, Cutoff, Capture, Executor-Poll und Terminalergebnis mitloggen. Fehlender IRQ muss genau einen Abschluss strikt nach dem Cutoff ergeben. Heap-Tiefstand, Stack-Hochwasser sowie die rollierenden Airtime-Fenster unter Transportlast mit vollen Kontaktlisten separat messen.

Den ersten widersprüchlichen Befund mit Rohtrace und Revision dokumentieren. Eine betroffene Kombination bleibt bis zum Nachweis und zur gesonderten Freigabe physisch gesperrt.


## Native SPI-/DIO-Kandidaten reproduzieren

Die Referenzen sind ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a`, das [0A-West-Manifest](baseline/zinkcore-west-resolved.yml) und `phase2-passive-reviewed` auf `ab8f42d5e9d0664b9ac48f818db0044dc056a501`. Der Lauf verwendet Linux x86_64, GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1, Python 3.13.5, West 1.5.0 und Zephyr SDK 1.0.1 mit Arm- und Xtensa-GCC 14.3.0. Für die Kandidaten einen frischen und von der passiven Referenz getrennten West-Baum verwenden.

```bash
cmake -S . -B /tmp/zp-hw-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zp-hw-release
ctest --test-dir /tmp/zp-hw-release --output-on-failure

cmake -S . -B /tmp/zp-hw-san -G Ninja -DCMAKE_BUILD_TYPE=Release   '-DCMAKE_C_FLAGS=-Werror -fno-pie' -DCMAKE_EXE_LINKER_FLAGS=-no-pie -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zp-hw-san
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1   ctest --test-dir /tmp/zp-hw-san --output-on-failure

cmake -S . -B /tmp/zp-hw-library -G Ninja -DCMAKE_BUILD_TYPE=Release   -DBUILD_TESTING=OFF -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zp-hw-library

repo=$PWD
candidate=$(integration/zephyr/prepare-candidates.sh "$zinkcore_checkout" "$baseline_0a_west")
export SOURCE_DATE_EPOCH=1796601600 TZ=UTC
for ring in 0 1; do
  for board in m1 t1000 heltec-ble heltec-wifi; do
    ZP_DIAG_RING="$ring" ZEPHYR_SDK_INSTALL_DIR="$sdk_for_board"       CMAKE_BUILD_PARALLEL_LEVEL=5 integration/zephyr/build-candidates.sh "$candidate" "$board"
  done
done
```

`sdk_for_board` vor dem Matrixlauf auf die gemeinsame SDK-Installation setzen oder je Board das passende Arm-/Xtensa-SDK einsetzen. Heltec verwendet Sysbuild mit MCUboot. Die Referenzverzeichnisse enthalten die passenden passiven Profile und deren getrennte Transportfragmente. In jedem Bericht die App-Regionen aus dem letzten Speicherbericht lesen. Bootloader und signierte App besitzen eigene Einträge im Hashmanifest.

```bash
cd "$candidate"
export ZEPHYR_TOOLCHAIN_VARIANT=host
for run in 'OFF OFF n' 'ON ON n' 'OFF ON y' 'ON OFF y'; do
  read -r dual ring san <<<"$run"
  out="zp-hw-sim-$dual-$ring-$san"
  west build -p always -b native_sim/native/64 -d "$out" "$repo/integration/zephyr/tests" --     -DZP_DUAL_PASSIVE="$dual" -DZP_DIAG_RING="$ring" -DCONFIG_ASAN="$san" -DCONFIG_UBSAN="$san"
  ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1     timeout 45 "$out/zephyr/zephyr.exe"
done
cd "$repo"
integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"
```

Im unveränderten Archiv des ZInkCore-Pins zusätzlich `python3 zephcore/scripts/board_manifest.py check` und `python3 tests/run.py run` ausführen. Im 0A-Referenzverzeichnis beide [Basishashlisten](baseline/README.md#heltec-v3-transport-baselines) mit `sha256sum -c` prüfen. Der [Hardware-Abnahmeplan](phase2-zephyr/HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only) beschreibt die ausschließlich später auszuführenden Geräteprüfungen.

### Nachprüfung der drei nativen Reviewbefunde

Der Vergleichsstand ist `83d5002e79e0bc48e3c3ed0baeafb2e88951fa66`. Für die alte und die korrigierte Revision je einen separat präparierten West-Baum bauen. `repo_83d5002` ist der archivierte alte Quellstand und `west_83d5002` dessen gepatchter West-Baum. `candidate` ist der neue Baum aus dem Abschnitt oben. Die Testfälle kompilieren unveränderte Funktionsdefinitionen aus dem jeweiligen Treiberstand mit synthetischen GPIO-/SPI-Endpunkten. Die CAD-Fälle kompilieren den jeweiligen Executor mit einer deterministischen Tickquelle.

```bash
for pair in 'lr1110 10000' 'spim 10000' 'cad 10000' 'cad 32768'; do
  read -r test ticks <<<"$pair"
  python3 integration/zephyr/tests/test_pinned_native.py "$west_83d5002" "$test" \
    --repo "$repo_83d5002" --ticks "$ticks"
  test "$?" -eq 1 || exit 1
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$test" \
    --ticks "$ticks" || exit 1
done
```

| Fall | Assert gegen `83d5002` | Korrektur |
| --- | --- | --- |
| LR1110 | Nach dem regulären RX-Start ist DIO1 weiterhin deaktiviert. | Dauer-RX, Duty-Cycle-RX und begrenztes Folge-RX erhalten den ersten simulierten Empfangs-IRQ. IRQ-Clear-Fehler, fehlgeschlagene GPIO-Aktivierung und eine an der Aktivierungsgrenze aktive DIO-Leitung verhindern einen erfolgreichen Start. |
| nRF-SPIM | Ohne Callback bleibt NSS aktiv. | NSS, Busbesitz, PM-Referenz und Completion werden auch bei gleichzeitig anstehendem END oder bereits abgearbeitetem Callback bereinigt. Danach läuft eine neue SPI-Transaktion mit dem SX126x-SetStandby-Befehl. |
| CAD | Ein IRQ mit scheinbar ausreichendem Abstand auf Basis der unteren Tickgrenzen liefert einen erfolgreichen Befund. | Frühzeitige CLEAR-/BUSY-Wörter führen zu CAD_ERROR. Gültige positive und negative Befunde bleiben möglich. Dispatch begrenzt Vorbereitung, Verarbeitung und Veröffentlichung bei 10.000 und 32.768 Ticks/s. |

Der vollständige Simulatorlauf bleibt bei 10.000 Ticks/s. Zusätzlich die native Suite bei 32.768 Ticks/s ausführen.

```bash
cd "$candidate"
ZEPHYR_TOOLCHAIN_VARIANT=host west build -p always -b native_sim/native/64 \
  -d sim-native-32768 "$repo/integration/zephyr/tests" -- -DZP_DUAL_PASSIVE=ON \
  -DZP_DIAG_RING=ON -DCONFIG_SYS_CLOCK_TICKS_PER_SEC=32768
timeout 45 sim-native-32768/zephyr/zephyr.exe '-test=hardware_cad::*'
```

In diesem Zusatzlauf bleiben die 14 älteren Simulatorfälle abgewählt. Ein explorativer Gesamtlauf bei 32.768 Ticks/s erreichte vier Fehler in älteren Tests mit exakten Mikrosekunden-Gleichheiten und brach anschließend ab. Zwei dieser Assertions wurden separat auf `83d5002` reproduziert. Das native CAD-Testset und die deterministischen nativen Treiberprüfungen decken den quantisierten Vertrag bei beiden Taktraten ab. Alle vier regulären Simulatorläufe werden unselektiert bei 10.000 Ticks/s ausgeführt.

Nach den Pristine-Builds wurden alle 16 Companion-Varianten mit dem finalen CAD-Quellstand erneut gelinkt. Es gelten dieselben SDKs, Profile und Zeitstempel wie oben.

```bash
for board in m1 t1000 heltec-ble heltec-wifi; do
  for profile in meshcore dual; do
    ZP_DIAG_RING=0 cmake --build "$candidate/zp-$board-$profile" --parallel 3
    ZP_DIAG_RING=1 cmake --build "$candidate/zp-$board-$profile-diag" --parallel 3
  done
done
cd "$candidate"
sha256sum -c "$repo/docs/phase2-zephyr/hardware-review-artifacts.sha256"
```

### Nachprüfung von ec07e21

Vergleichsrevision ist `ec07e217cae7e7e3c507587fbecd362af46d46b5`. Im West-Baum des Vergleichsstands wurden alle 32 Einträge in `hardware-review-artifacts.sha256` erfolgreich gegen die gespeicherten Images geprüft. Die Nacharbeit verwendet dieselben ZInkCore-, Zephyr- und Modul-Pins, dieselbe Toolchain und dieselben Buildvarianten wie oben. Beide neuen Host-Fixtures kompilieren unveränderte gepatchte Funktionsdefinitionen aus dem jeweiligen West-Baum. Modelliert werden Chipantworten, SPI- und GPIO-Fehler, der SPIM-Abschluss und die Busarbitrierung. Die sechs positiven Harness-Läufe bestanden zusätzlich mit `cc -g -fno-pie -no-pie -fsanitize=address,undefined` und denselben Sanitizer-Optionen wie CTest.

```bash
set -euo pipefail
for spec in 'lr1110-routing ret == -EIO' 'spim-nss !bus.active_at_unlock'; do
  read -r test assertion <<<"$spec"
  result=0
  python3 integration/zephyr/tests/test_pinned_native.py "$west_ec07e21" "$test"     >"$test-ec07e21.log" 2>&1 || result=$?
  test "$result" -eq 1
  grep -F "$assertion" "$test-ec07e21.log"
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$test"
done
for spec in 'lr1110 10000' 'spim 10000' 'cad 10000' 'cad 32768'; do
  read -r test ticks <<<"$spec"
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$test" --ticks "$ticks"
done
```

| Fall | Gezielter Fehler auf `ec07e21` | Positiver Lauf der Nacharbeit |
| --- | --- | --- |
| `lr1110-routing` | Die RX-Vorbereitung und der Start melden Erfolg, obwohl der LR1110-Routingschreibzugriff scheitert. | Dauer-RX, Duty-Cycle-RX, begrenztes Folge-RX und vollständiger RX-Wiedereintritt geben den Fehler zurück. Weitere Starts bleiben gesperrt. Standby, geprüfter IRQ-Abschluss und erfolgreiche Neukonfiguration erlauben wieder den ersten simulierten Empfangs-IRQ. |
| `spim-nss` | Die SPI-Arbitrierung wird freigegeben, während HAL-NSS aktiv ist. | Die GPIO- und Controllerpfade prüfen beide Besitzmodelle. Getestet sind Timeout ohne Callback, ausstehendes END und verspätete Softwarezustellung, Callback unmittelbar vor Abort, GPIO-Fehler bei Assert und Deassert, konkurrierende Zugriffe, nachfolgendes SetStandby, HAL-Wakeup und beide HOLD-Konfigurationen. |

Für die vollständige Wiederholung gelten die Befehle unter [Native SPI-/DIO-Kandidaten reproduzieren](#native-spi-dio-kandidaten-reproduzieren). Verwendet wurden 16 Pristine-Companion-Builds im frischen West-Baum. Der Hostlauf verwendete GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1 und `-Werror`. Release und ASan/UBSan bestanden mit je 7/7. Der separate Bibliotheksbuild bestand. LeakSanitizer war deaktiviert. Die vier `native_sim/native/64`-Läufe bei 10.000 Ticks/s bestanden mit je 21/21. Der Zusatzlauf bei 32.768 Ticks/s bestand mit 7/7 CAD-Prüfungen bei 14 abgewählten älteren Fällen. Der ZInkCore-Pin bestand 47 Manifeste, 268/268 originale Hostfälle und 270/270 mit RX-Replay. Alle 12 gespeicherten 0A-Image-Hashes wurden geprüft.

Die 16 App-Linkerberichte und aufgelösten Konfigurationen werden gegen dieselben Profile und Ringmodi von `ec07e21` verglichen. Die ELF-Auszüge dokumentieren die TX-Abweisung in den gelinkten Einstiegspunkten. Die Image-Hashes des neuen Stands lassen sich aus dessen West-Baum prüfen.

```bash
(cd "$west_ec07e21" && sha256sum -c "$repo/docs/phase2-zephyr/hardware-review-artifacts.sha256")
(cd "$candidate" && sha256sum -c "$repo/docs/phase2-zephyr/hardware-lr1110-artifacts.sha256")
```

Die Geräteabnahme bleibt zurückgestellt. Es gab keinen Gerätetest, Flashvorgang oder HF-Test.

### Nachprüfung von 7373fbf

Vergleichsrevision ist `7373fbfc4b5eb3f0a48751c3d44ef339091d9b2e`. Das skriptbasierte Prüfsystem kompiliert Funktionsdefinitionen aus zwei isolierten, gepatchten West-Bäumen. Für die LR1110-Befehlsfehler laufen der tatsächliche Zephyr-HAL, die gepinnten Semtech-Funktionen und die nativen RX-Aufrufer gegen einen synthetischen SPI-/BUSY-/DIO-Endpunkt. Beim M1 laufen der SSD16xx-Befehlspfad, die MIPI-DBI-Freigabe und der SPIM-Treiber gegen synthetische GPIO-/SPI-Endpunkte. Die E-Paper-Prüfung kompiliert den gepinnten CFB-Aufrufer mit simulierten Framebuffer- und Paneloperationen.

| Lauf | Gezielte Assertion auf `7373fbf` | Positiver Lauf der Nacharbeit |
| --- | --- | --- |
| `lr1110-command` | `rx_start_mode(&dev, mode) == -EIO` | DIO1-Routing mit abgelehntem Befehl sperrt alle drei RX-Pfade. |
| `lr1110-clear` | `rx_start_mode(&dev, mode) == -EIO` | Abgelehnter IRQ-Clear sperrt alle drei RX-Pfade auch bei bereits inaktiver DIO-Leitung. |
| `lr1110-reset` | `radio.reset_clears == 1` | Ein abgelehnter Standby- oder GetStatus-Befehl lässt die Sperre und Resetursache bestehen. Nach der Quittierung bleibt ein abgelehnter Wiederaufbau vorgemerkt. Der nächste erfolgreiche Versuch konfiguriert den Chip und erlaubt den ersten RX-IRQ. |
| `spim-display` | `ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO` | Fehlerweitergabe, blockierte Folgetransfers bis zur Deassertion, unabhängiger SPI2-Transfer, nächster Displaytransfer und Erhalt des ursprünglichen Transferfehlers bestehen. Bei regelmäßigem und periodischem Refresh wird der neue Bildhash erst nach erfolgreichem Flush gespeichert. |

Für die beiden LR1110-Schreibbefehle starten die Negativtests mit `CMD_PERR`. Die positive Matrix umfasst auch `CMD_FAIL`, `CMD_DAT` und einen reservierten Status, jeweils mit erfolgreicher SPI-Übertragung und BUSY-Freigabe.

```bash
repo=$PWD
# west_7373fbf aus dem archivierten Ausgangscommit, candidate aus der Nacharbeit
for test in lr1110-command lr1110-clear lr1110-reset spim-display; do
  result=0
  python3 integration/zephyr/tests/test_pinned_native.py "$west_7373fbf" "$test" \
    >"$test-7373fbf.log" 2>&1 || result=$?
  test "$result" -eq 1 || exit 1
done
grep -F 'rx_start_mode(&dev, mode) == -EIO' lr1110-{command,clear}-7373fbf.log
grep -F 'radio.reset_clears == 1' lr1110-reset-7373fbf.log
grep -F 'ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO' spim-display-7373fbf.log

export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
for test in lr1110 lr1110-routing lr1110-command lr1110-clear lr1110-reset spim spim-nss spim-display cad; do
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$test" --sanitizers
done
python3 integration/zephyr/tests/test_pinned_native.py "$candidate" cad --ticks 32768 --sanitizers
```

Die vollständige Wiederholung folgt den [Befehlen für native Kandidaten](#native-spi-dio-kandidaten-reproduzieren). Linux x86_64, GCC 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0, Zephyr SDK 1.0.1 mit Arm/Xtensa GCC 14.3.0. Die Firmware-Pins sind ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a` und die Module aus [der eingefrorenen West-Auflösung](baseline/zinkcore-west-resolved.yml).

- Host Release und getrenntes ASan/UBSan mit `-Werror` je 7/7 CTest. Kein CTest übersprungen. Der Build mit `BUILD_TESTING=OFF` bestand. LeakSanitizer war deaktiviert.
- Vier unselektierte Läufe auf `native_sim/native/64` bei 10.000 Ticks/s je 21/21. Zusatzlauf `-test=hardware_cad::*` bei 32.768 Ticks/s mit 7/7 und 14 abgewählten älteren Fällen. Die beiden nativen CAD-Hostläufe decken beide Tickraten ab.
- `python3 zephcore/scripts/board_manifest.py check` mit 47 Manifesten und null Fehlern. `python3 tests/run.py run` mit 268/268, `integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"` mit 270/270. Beide 0A-Hashlisten mit zusammen 12/12.
- Die Companion-Matrix verwendet je 16 Pristine-Builds im Vergleich und im korrigierten Stand. Der letzte LR1110-spezifische Stand wurde in allen vier T1000-E-Varianten erneut mit `west build -p always` gebaut. Ressourcen, Kconfig und ELF-Sendeabweisung stehen im [Ressourcenvergleich](RESOURCE_BUDGET.md#nachprüfung-von-7373fbf).

### Nachprüfung von 2de027f

Ausgangsrevision ist `2de027f897cf19aca9363708c1443ae0eaf9ea93`. Die neuen Fälle kompilieren gepinnte native Funktionsdefinitionen mit synthetischem SPI-, BUSY-, GPIO- und Panel-Endpunkt. Auf dem Ausgangsstand enden alle acht Fälle mit der angegebenen Assertion und Exitcode 1. Auf der Korrektur bestehen sie regulär und mit ASan/UBSan.

| Fall | Gezielte Beobachtung am Ausgangsstand |
| --- | --- |
| `lr1110-rebuild` | `lora_radio_configure(...) == -EIO` scheitert, weil ein abgelehntes DriveDiosInSleepMode den Wiederaufbau durchlässt. Danach prüft der Fall die abgewiesenen Zwischenbefehle und die vollständige erfolgreiche Wiederholung bei bereits quittiertem Reset. |
| `lr1110-cad-command` | `test_write(&hal, 0x0218) == LR11XX_STATUS_ERROR` scheitert bei abgelehntem SetCad. Auf der Korrektur wird der erfolgreiche Command-Return erst nach gültigem Post-BUSY-Status erfasst. |
| `lr1110-irq-race` | `irq == (header \| done) && radio.clear_writes == 2` scheitert. `RX_DONE` wird beim Clear von `HEADER_VALID` eingespielt. |
| `lr1110-irq-read` | `lr11xx_irq_get(&dev, &irq) == -EIO` scheitert. Ein SPI-Lesefehler mit gesetztem `RX_DONE` wird quittiert und als IRQ 0 behandelt. |
| `lr1110-irq-status` | Dieselbe Fehler-Assertion scheitert. Die Korrektur verwirft FAIL, PERR, DAT, reservierten Status, Reset und ein unzulässiges IRQ-Bit ohne Clear. |
| `lr1110-irq-repeat` | `radio.clear_writes == 1 && radio.irq_notes == 1` scheitert nach dem zweiten Aufruf für ein bereits erledigtes IRQ. Der nächste echte Abschluss wird separat verarbeitet. |
| `lr1110-irq-incomplete` | Die Fehler-Assertion scheitert bei nicht beendbarer IRQ-Nachlese. Die Korrektur zählt und protokolliert den Verlust und hält den RX-/CAD-Pfad gesperrt. |
| `spim-display-cache` | `display_calls[DRAW] == draws + 1` scheitert beim erneuten Anfordern des vor dem Fehler angezeigten Bilds. Die Korrektur durchläuft erneut Blanking, Weißfüllung, Unblank und realen SPI3-Framebuffer-Flush. Jede der vier Stufen wird auch einzeln mit simuliertem Fehler geprüft. Der Treibertest prüft SPI2 während bestehender SPI3-Sperre. |

Für `west_2de027f` die gepinnten LR1110- und Displayquellen aus dem Archiv der Ausgangsrevision mit `integration/zephyr/zinkcore.patch` und dem damaligen `integration/zephyr/hardware/zink.patch` präparieren. Als `candidate` den gepatchten Prüfbaum aus [Native SPI-/DIO-Kandidaten reproduzieren](#native-spi-dio-kandidaten-reproduzieren) verwenden. Der Fixture-Runner kommt für beide Stände aus der Korrektur. Der erwartete Exitcode allein genügt nur zusammen mit der passenden Assertion aus der Tabelle.

```bash
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
for case in lr1110-rebuild lr1110-cad-command lr1110-irq-{race,read,status,repeat,incomplete} spim-display-cache; do
  result=0
  python3 integration/zephyr/tests/test_pinned_native.py "$west_2de027f" "$case" \
    >"$case-2de027f.log" 2>&1 || result=$?
  test "$result" -eq 1 || exit 1
done
for options in '' --sanitizers; do
  for case in lr1110 lr1110-{routing,command,clear,reset,rebuild,cad-command} \
    lr1110-irq-{race,read,status,repeat,incomplete} spim spim-{nss,display,display-cache} cad; do
    python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$case" ${options:+$options} || exit 1
  done
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" cad --ticks 32768 ${options:+$options} || exit 1
done
```

Die übrigen Prüfungen folgen denselben Host-, Simulator- und Companion-Befehlen wie bei den [nativen Kandidaten](#native-spi-dio-kandidaten-reproduzieren). Linux x86_64, GCC 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0 und Zephyr SDK 1.0.1 mit Arm/Xtensa GCC 14.3.0. Verwendet wurden ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a` sowie die [eingefrorenen Modul-Pins](baseline/zinkcore-west-resolved.yml).

- Host Release und getrenntes ASan/UBSan mit `-Werror` je 7/7 CTest. Kein CTest übersprungen. Der separate Bibliotheksbuild mit `BUILD_TESTING=OFF` bestand. LeakSanitizer war deaktiviert.
- Native Treiber-Harnesses 18/18 regulär und 18/18 mit ASan/UBSan einschließlich Ausführung der CAD-Fixture bei beiden Tickraten.
- Vier unselektierte Läufe auf `native_sim/native/64` bei 10.000 Ticks/s je 21/21. Die 32.768-Ticks/s-Auswertung folgt unten.
- `python3 zephcore/scripts/board_manifest.py check` mit 47 Manifesten und null Fehlern. `python3 tests/run.py run` 268/268. `integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"` 270/270. Zwei 0A-Hashlisten zusammen 12/12.
- Die 16 Companion-Varianten wurden auf dem finalen Quellstand im isolierten West-Baum geprüft. Für Heltec stammen die Werte aus frischen `west build -p always`-Läufen über `build-candidates.sh` mit dem jeweiligen Transportfragment. Die nRF-Varianten wurden nach der letzten betroffenen Treiberänderung bis zum Link erneut gebaut. Ressourcen und Sendesperren siehe [Ressourcenvergleich](RESOURCE_BUDGET.md#nachprüfung-von-2de027f).

#### Simulator bei 32.768 Ticks/s

Im Dual-Profil mit Ring bestehen die sieben Fälle aus `hardware_cad`. Der Filter `-test=hardware_cad::*` wählt dabei die folgenden 14 älteren Fälle ab. Jeder davon wurde auf Ausgangsstand und Korrektur separat mit `timeout 12 zephyr.exe "-test=<Suite>::<Test>"` ausgeführt. Beide Stände liefern dieselben neun Erfolge und fünf Fehler. Bei den Fehlern setzt der jeweilige Fall exakte Mikrosekunden-Gleichheit voraus, obwohl ein Tick hier rund 30,52 µs umfasst. Die Assertions wurden nicht geändert. Die Ergebnisse qualifizieren die ältere Suite bei dieser Tickrate nicht vollständig.

| Suite | Test | Einzellauf auf beiden Ständen |
| --- | --- | --- |
| adapter | `test_watchdog_wakes_after_equal_poll_without_irq` | Fehlschlag, `now == cutoff`, `test_adapter.c:178` |
| adapter | `test_boundary_irq_visible_to_late_executor` | Fehlschlag, `now == cutoff`, `test_adapter.c:194` |
| adapter | `test_capture_during_stop_survives_failed_quiet_and_fences_old_token` | Bestanden |
| adapter | `test_no_rf_before_trigger` | Bestanden |
| adapter | `test_late_capture_charges_reservation` | Bestanden |
| adapter | `test_offline_gate_and_rx` | Bestanden |
| chip_adapter | `test_boundary_and_missing_irq` | Fehlschlag, `now == cutoff`, `test_chip_adapter.c:344` |
| chip_adapter | `test_stop_race_and_fault_injection` | Bestanden |
| chip_adapter | `test_reject_before_trigger_and_uncertain_handoff` | Bestanden |
| chip_adapter | `test_cad_busy_timeout_and_exclusive_start` | Bestanden |
| chip_adapter | `test_tx_preparation_failure_across_deadline` | Fehlschlag, `now == tx_dispatch + delay`, `test_chip_adapter.c:501` |
| chip_adapter | `test_other_preparation_failures` | Bestanden |
| chip_adapter | `test_cad_start_relative_timing` | Fehlschlag, `cad_started == dispatch + preparation + command`, `test_chip_adapter.c:592` |
| chip_adapter | `test_owner_and_config_fault_require_restart_guard` | Bestanden |

Diese Nachprüfung erfolgte ohne Gerätezugriff, Flashen und HF-Aussendung. RX-/CAD-only bleibt bis zur unabhängigen Nachprüfung zurückgestellt. Physischer LoRa-TX bleibt gesperrt.

### Nacharbeit zu 0b59ede

Die permanenten Treiberregressionen kompilieren die Treiberfunktionen aus den aufbereiteten West-Bäumen beider Revisionen mit denselben synthetischen Testendpunkten.

| Fall | Reproduktion auf `0b59edebf99cee9a9f23da64729d0489f683ac2a` | Nachweis auf der Korrektur |
| --- | --- | --- |
| `lr1110-irq-header-error` | Separater `HEADER_ERROR`, leerer IRQ-Durchlauf, separater `RX_DONE`. `radio.standby_at_clear == (scenario == 0 ? 1U : 0U)` schlägt fehl, weil vor dem Puffer-Clear kein Standby-Befehl erfolgt. | Selektives Clear für beide IRQ-Wörter, bytegleicher Payload-Read vor Standby und Puffer-Clear danach. Abgelehntes Standby und fehlgeschlagener Puffer-Clear sperren RX. Nach erfolgreicher Korrektur und nach Abbruch erfolgt im nächsten regulären Einzel-RX keine zusätzliche Standby-Korrektur. |
| `spim-display-busy` | `ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO` schlägt fehl. Ein negativer BUSY-Lesewert lässt den SPI-Transfer starten. | Initialer GPIO-Fehler und Fehler nach BUSY-High liefern den ursprünglichen Fehlercode vor MIPI-DBI-Write bzw. -Read. Der BUSY-Fehler im CFB-Flush lässt den Cache ungültig. Nach BUSY-Low erzwingt der zuvor gespeicherte Bildhash erneut einen Vollrefresh mit Flush. |

`west_0b59ede` stammt aus den Patches der Ausgangsrevision. `candidate` folgt den Befehlen unter [Native SPI-/DIO-Kandidaten reproduzieren](#native-spi-dio-kandidaten-reproduzieren). Für beide Bäume läuft der Fixture-Runner aus der Korrektur. Beide Baseline-Läufe liefern Exitcode 1 mit der jeweiligen Assertion aus der Tabelle.

```bash
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
for case in lr1110-irq-header-error spim-display-busy; do
  result=0
  python3 integration/zephyr/tests/test_pinned_native.py "$west_0b59ede" "$case" \
    >"$case-0b59ede.log" 2>&1 || result=$?
  test "$result" -eq 1 || exit 1
done
for options in '' --sanitizers; do
  for case in lr1110 lr1110-{routing,command,clear,reset,rebuild,cad-command} \
    lr1110-irq-{race,read,status,repeat,incomplete,header-error} \
    spim spim-{nss,display,display-cache,display-busy} cad; do
    python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$case" ${options:+$options} || exit 1
  done
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" cad --ticks 32768 ${options:+$options} || exit 1
done
```

Die übrigen Prüfungen folgen den Host-, Simulator-, MeshCore- und Companion-Befehlen im Abschnitt für die nativen Kandidaten. Linux x86_64, GCC 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0 und Zephyr SDK 1.0.1 mit Arm/Xtensa GCC 14.3.0. Verwendet wurden ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a` und die [eingefrorenen Modul-Pins](baseline/zinkcore-west-resolved.yml).

- Native Treiber-Harnesses 20/20 regulär und 20/20 mit ASan/UBSan. Host Release und ASan/UBSan je 7/7 CTest mit `-Werror`. Separater Bibliotheksbuild bestanden. LeakSanitizer war deaktiviert.
- Vier unselektierte Läufe auf `native_sim/native/64` bei 10.000 Ticks/s je 21/21. Bei 32.768 Ticks/s 7/7 native CAD-Fälle. Die 14 älteren Fälle wurden separat mit `timeout 12 zephyr.exe "-test=<Suite>::<Test>"` ausgeführt. Neun bestanden. Fünf reproduzierten die bekannten Timing-Assertions aus [Simulator bei 32.768 Ticks/s](#simulator-bei-32768-tickss).
- MeshCore-Regression mit 47 Manifesten und null Fehlern, 268/268 originalen ZInkCore-Hostfällen, 270/270 mit RX-Replay und 12/12 gespeicherten 0A-Image-Hashes.
- 16/16 Companion-Pristine-Builds über `build-candidates.sh` mit `CMAKE_BUILD_PARALLEL_LEVEL=6`. Im Vergleich zu `0b59ede` belegen beim T1000-E MeshCore, MeshCore mit Ring und Dual ohne Ring je 128 B mehr Flash, Dual mit Ring 32 B mehr. M1 und Heltec bleiben bei denselben statischen Flash-, RAM- und gegebenenfalls IRAM-Werten. Die 16 Heltec-App- und MCUboot-Dateien stimmen mit den gespeicherten SHA-256-Werten überein. Alle 16 BIN- und UF2-Dateien von M1 und T1000-E ändern sich erwartungsgemäß. Keine neuen Build-Warnungen.
- Aufgelöste Transport-, Kontakt-, Tick-, Heap- und Stackwerte gegen die jeweilige App-`.config` der Ausgangsrevision geprüft. `CONFIG_ZEPHCORE_LORA_RX_DUTY_CYCLE=n` gilt in allen 16 App-Konfigurationen. Prüfung mit dem vom Build konfigurierten `CMAKE_OBJDUMP` und `--disassemble=<Symbol>`: `lora_radio_send` und `lora_radio_zc_send_async` in allen Varianten sowie `lora_radio_test_cw` auf M1/Heltec und `lr11xx_hal_write` auf T1000-E erreichen `zp_hw_refuse_tx`.

Die Nacharbeit lief vollständig offline. Es gab keinen Gerätezugriff, kein Flashen und keine HF-Aussendung.

## Heltec BLE-Abnahmekandidat

Ausgangsrevision `4d387af4db08ecd2b91ce84d289bb95820861f70` (Tag `phase2-hardware-binding-reviewed`), Kandidat `codex/phase2-heltec-acceptance`. Ausführung auf Linux x86_64 mit Host GCC/G++ 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0 und Zephyr SDK 1.0.1/Xtensa GCC 14.3.0. Pins und Buildumgebung stehen in der [Abnahmeanleitung](phase2-zephyr/HELTEC_ACCEPTANCE.md#build-reproduzieren).

```bash
cmake -S . -B /pfad/host-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /pfad/host-release
ctest --test-dir /pfad/host-release --output-on-failure
cmake -S . -B /pfad/host-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-Werror -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie \
  -DZEPHPACKET_SANITIZERS=ON
cmake --build /pfad/host-asan
ASAN_OPTIONS=detect_leaks=0 ctest --test-dir /pfad/host-asan --output-on-failure
integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"
```

Release und ASan/UBSan je 7/7 ohne abgewählte CTest-Fälle. LeakSanitizer war deaktiviert. Der ZInkCore-Host-Replay besteht mit 270/270. Er vergleicht die RX-Übergabe in beiden passiven Profilen bytegleich und genau einmal gegen den gepinnten Dispatcher.

Im jeweils separat gebauten West-Baum auf den angegebenen Revisionen ausführen:

```bash
python3 integration/zephyr/tests/test_rx_recovery.py "$baseline_west"
python3 integration/zephyr/tests/test_rx_recovery.py "$baseline_west" --sanitizers
python3 integration/zephyr/tests/test_rx_recovery.py "$candidate"
python3 integration/zephyr/tests/test_rx_recovery.py "$candidate" --sanitizers
for ticks in 10000 32768; do
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" cad --ticks "$ticks"
  ASAN_OPTIONS=detect_leaks=0 python3 integration/zephyr/tests/test_pinned_native.py \
    "$candidate" cad --ticks "$ticks" --sanitizers
done
for check in lr1110-routing lr1110-reset lr1110-rebuild lr1110-irq-read lr1110-irq-header-error; do
  python3 integration/zephyr/tests/test_pinned_native.py "$candidate" "$check"
  ASAN_OPTIONS=detect_leaks=0 python3 integration/zephyr/tests/test_pinned_native.py \
    "$candidate" "$check" --sanitizers
done
```

Die gezielte Reproduktion scheitert auf `4d387af` in beiden Läufen an der ausgebliebenen Recovery. Beide Korrekturläufe bestehen mit dem normalen SX1262-Recovery-Vertrag und dem separaten LR1110-Konfigurations-Recovery-Hook. Die Fixture injiziert den asynchron entwerteten Treiberzustand. Sie prüft die Cacheentscheidung aus dem Companion und die unmittelbare Ablehnung bei ungültiger Konfiguration aus dem nativen Aufrufpfad. Weitere Prüffälle sind fehlgeschlagene Wiederherstellung, fehlgeschlagene Modemkonfiguration, Drosselung und anschließender RX-Neustart. Die vier CAD- und zehn gezielten LR1110-Läufe bestanden. Die Harnesses verwenden simulierte Zeit und Chipzustände.

Offline-Gegenproben zum Abnahmeablauf: Generator mit Standardwerten und mit `--via TRACE-15` ausgeführt. Die C-Gegenprobe akzeptiert die UI-Payloads mit 34 und 41 Bytes und weist eine falsche PHY-CRC beziehungsweise eine mutierte AX.25-FCS ab. Der Python-Prüfclient wurde mit simuliertem GATT über zwei Verbindungen ausgeführt. Geräteinfo meldet 120 Kontakte, Core-/Radio-Stats werden dekodiert, ein fremdes Push-Paket bleibt unbeachtet und ein Abbruch löst die erneute Abfrage aus. Das BlueZ-Backend und die elektrische UART-Ausgabe bleiben an echter Hardware zu prüfen.

Für den Build zuerst den isolierten West-Baum wie in der [Anleitung](phase2-zephyr/HELTEC_ACCEPTANCE.md#build-reproduzieren) vorbereiten. Anschließend:

```bash
integration/zephyr/build-candidates.sh "$candidate" heltec-acceptance
integration/zephyr/build-candidates.sh "$candidate" heltec-ble
```

Der zweite Aufruf baut MeshCore-only und Dual ohne Abnahmelogger als Kompatibilitätsprüfung. Die aufgelöste Gerätekonfiguration und Disassembly des Abnahme-ELF belegen BLE, 120 Kontakte, deaktiviertes Duty-Cycle-RX und die bestehenden Ablehnungen für natives synchrones und asynchrones TX sowie CW. Die SX1262-HAL-Sperre deckt `SetTx`, beide Testträger-Einstiege und einen von CAD-only abweichenden Exit-Modus ab. Diese Etappe wiederholt weder die vollständige Board-Buildmatrix noch die vollständige Zephyr-Simulatormatrix. Es fanden weder Flash- noch Gerätezustandsprüfungen oder HF-Aussendungen statt.

Der Linker meldet für das Abnahmeprofil 655.012 B FLASH, 95.804 B IRAM und 308.016 B DRAM. Gegenüber dem gleich gebauten Dual-Profil ohne Abnahmelogger sind das +736 B FLASH, +5.132 B IRAM und +13.088 B DRAM. Der konfigurierte Kernel-Heap bleibt bei 45.056 B, Main-/Workqueue-Stacks bei 6.144/4.096 B. MCUboot ist in den drei Builds bytegleich und stimmt mit der abgelegten Hardware-Review-Prüfsumme überein. Laufzeitreserven werden in der Geräteabnahme gemessen. Die drei Builds melden die bekannten Kconfig-Warnungen zu `HW_STACK_PROTECTION`, `MCUBOOT_UPDATE_FOOTER_SIZE` und `SETTINGS_FILE_PATH`.

## Heltec SX1262 P1-Diagnose

Linux x86_64, GCC/G++ 14.2.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, West 1.5.0 und Zephyr SDK 1.0.1/Xtensa GCC 14.3.0. Vergleichsbasis ist `b41cc66c18f5852ccc30e4c7252fe8e596828909`. Die beiden Heltec-Builds verwenden die gepinnten West-Revisionen aus der [Abnahmeanleitung](phase2-zephyr/HELTEC_ACCEPTANCE.md#build-reproduzieren).

```bash
cmake -S . -B "$release" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build "$release"
ctest --test-dir "$release" --output-on-failure
cmake -S . -B "$asan" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-Werror -fno-pie" -DCMAKE_EXE_LINKER_FLAGS=-no-pie \
  -DZEPHPACKET_SANITIZERS=ON
cmake --build "$asan"
ASAN_OPTIONS=detect_leaks=0 ctest --test-dir "$asan" --output-on-failure
integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"

export ASAN_OPTIONS=detect_leaks=0
for ticks in 10000 32768; do
  for mode in normal sanitized; do
    flags=()
    if [[ "$mode" == sanitized ]]; then flags+=(--sanitizers); fi
    python3 integration/zephyr/tests/test_sx1262_p1.py "$diagnosis" "$baseline" "$baseline_repo" \
      --ticks "$ticks" "${flags[@]}"
    python3 integration/zephyr/tests/test_pinned_native.py "$diagnosis" cad --ticks "$ticks" "${flags[@]}"
  done
done
python3 integration/zephyr/tests/test_rx_recovery.py "$diagnosis"
python3 integration/zephyr/tests/test_rx_recovery.py "$diagnosis" --sanitizers
```

- CTest Release 7/7 und ASan/UBSan 7/7. In diesen Läufen gab es keine übersprungenen Tests. LeakSanitizer war deaktiviert.
- Vier P1-Vergleiche mit je 14 synthetischen Fällen. Der Vergleich zieht die gebauten SX1262-Funktionen beider West-Bäume heran. Die Reihenfolge und Anzahl der SPI-/GPIO-Aufrufe, der virtuelle Funkzeitverlauf, die Rückgaben und Sperren stimmen überein. Die Prüfungen der Datensätze trennen BUSY, Transferfehler und verworfenen Status trotz plausiblem IRQ-Wort. Die Recovery-Injektionen prüfen alle fünf Teilschritte, den ursprünglichen GPIO-Fehler, Auslöser und Token sowie den Erhalt des ersten Datensatzes über Wiederholungen. Die HAL-Stichproben zu den gesperrten TX-Einstiegen erreichen keinen SPI-Aufruf. Vier weitere native CAD-Fristprüfungen bestanden.
- Companion-/native RX-Recovery-Harness für SX1262 und LR1110 regulär und mit ASan/UBSan bestanden. Abgedeckt sind asynchrone Sperre, erneute Konfiguration trotz Cache, Fehler bei Recovery oder Modemkonfiguration, begrenzte Wartungsversuche und RX-Wiederanlauf. Gepinnter MeshCore-Host-Replay 270/270 mit einmaliger bytegleicher Übergabe in beiden passiven Profilen.
- Zwei Heltec-V3 Pristine-Builds mit geprüftem App-Kconfig-Vergleich, ELF-Disassemblierung und SHA-256. Die bekannten Kconfig-Warnungen zu `HW_STACK_PROTECTION`, `MCUBOOT_UPDATE_FOOTER_SIZE` und `SETTINGS_FILE_PATH` treten in beiden Builds auf. Der vollständige Simulatorlauf und die weitere Board-Buildmatrix wurden für diese Diagnose nicht wiederholt. Hardware, HF und Anwenderabnahme stehen aus. [Buildvergleich und Geräteverfahren](phase2-zephyr/SX1262_P1_DIAGNOSIS.md)


Die unabhängige Nachprüfung wiederholte die vier SX1262-P1-Vergleiche mit je 14 Fällen. Der Neubau aus `1a634d7` reproduzierte die App- und MCUboot-Binärdateien bytegleich. Als eigenständige Geräteevidenz ist ein kontrolliertes CAD-Fenster auf dem Heltec V3 dokumentiert. Die BUSY-/SPI-/GPIO-Rückgaben und SPI-Rohantworten stammen aus dem UART-Datensatz des Treibers. Ein externer SPI- oder HF-Mitschnitt lag für diesen Lauf nicht vor. [Gerätebefund](phase2-zephyr/SX1262_P1_DIAGNOSIS.md#kontrollierter-gerätelauf-am-7-dezember-2026)


## SX1262-Korrektur für Command-Status 1

Vergleichsbasis ist der Diagnose-Commit `1a634d731480beab6a901793192db9e18f08e170`. Beide West-Bäume wurden mit `heltec-sx1262-p1` aus den vorgegebenen Pins frisch gebaut. Die aufgelöste App-Konfiguration stimmt nach Normalisierung der West-Pfade überein. MCUboot und das Vergleichsimage reproduzieren ihre vorherigen SHA-256-Werte. Die statisch geprüften TX-Sperren sind im Fix-ELF vorhanden. [Build und Prüfsummen](phase2-zephyr/SX1262_P1_DIAGNOSIS.md#gezielte-korrektur-der-beiden-statusprüfungen)

```bash
export ASAN_OPTIONS=detect_leaks=0
for ticks in 10000 32768; do
  for mode in normal sanitized; do
    flags=()
    if [[ "$mode" == sanitized ]]; then flags+=(--sanitizers); fi
    python3 integration/zephyr/tests/test_sx1262_p1.py "$fix" "$prior" "$prior_repo"       --status-fix --ticks "$ticks" "${flags[@]}"
    python3 integration/zephyr/tests/test_pinned_native.py "$fix" cad --ticks "$ticks" "${flags[@]}"
  done
done
python3 integration/zephyr/tests/test_rx_recovery.py "$fix"
python3 integration/zephyr/tests/test_rx_recovery.py "$fix" --sanitizers
integration/zephyr/test-rx-baseline.sh "$zinkcore_checkout"
```

- Je 14 unveränderte Bus-/GPIO-/Fristvergleichsfälle und zehn gezielte Statusfälle bei beiden Tickraten, je regulär und mit ASan/UBSan. Die neuen Fälle decken CAD_CLEAR und CAD_BUSY, Standby-Recovery, falschen Modus an beiden Lesepunkten, fremde IRQ-Bits sowie die Befehlsstatus 3, 4, 5 und 7 ab. Die gemessenen Antwortbytes dienen als Fixture für CAD_CLEAR und Standby. Der unabhängige Review wiederholte die vier Vergleichsläufe.
- Vier native CAD-Fristprüfungen bestanden. Companion-/native RX-Recovery-Harness für SX1262 und LR1110 regulär und mit ASan/UBSan bestanden. MeshCore-Host-Replay 270/270.
- CTest Release 7/7 und ASan/UBSan 7/7 mit den oben dokumentierten Befehlen. Keine Überspringungen. LeakSanitizer deaktiviert. Die vollständige Simulator- und Boardmatrix war für die beiden SX1262-Prüfungen nicht Teil dieses Laufs.


Der korrigierte Build wurde nach unabhängigem Review nur in Slot 0 des Heltec geschrieben und durch Esptool verifiziert. Im Geräteversuch nahmen die MeshCore-RX-Zähler sowohl nach CAD_CLEAR als auch nach CAD_BUSY weiter zu. Beide Proben endeten mit bestätigtem Standby. TX-Zähler und TX-Airtime blieben null. Der Gerätelauf belegt den fixierten PHY-Fall und ersetzt keine breitere Board- oder HF-Qualifikation. [Gerätenachweis](phase2-zephyr/SX1262_P1_DIAGNOSIS.md#heltec-geräteprüfung-der-korrektur)


## Heltec-Passivabnahme mit aktiver CAD-Probe

Am bereits installierten Build `ff72c2f` liefen UART und BLE parallel. Der BLE-Client las `get radio`, `get probe.interval`, `get cad.stats` und Companion `GET_STATS` für Core, Radio und Pakete. An UART0 wurden die bestehenden Radio- und AX.25-Ausgaben mitgeschnitten. Die Uptime und Token der CAD-Abschlüsse wurden mit zwei nachfolgenden BLE-Zählerständen abgeglichen. Der passive MeshCore-Empfang nach CAD_CLEAR und CAD_BUSY ist damit bestätigt. Ein kontrollierter Referenzsatz für die Zustellquote und eine AX.25-Prüfquelle fehlten. [Evidenz und Grenzen](phase2-zephyr/HELTEC_ACCEPTANCE.md#passivlauf-mit-dem-cad-statusfix-am-7-dezember-2026)

```bash
cmake -S . -B "$release" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build "$release"
ctest --test-dir "$release" --output-on-failure
python3 integration/zephyr/tools/ax25_ui_payload.py
python3 integration/zephyr/tools/ax25_ui_payload.py --via TRACE-15
```

CTest bestand 7/7. Eine separate C-Gegenprobe band `rx_dispatch.c`, `classify.c` und `ax25.c` mit `-fsanitize=address,undefined -fno-pie -no-pie` ein. Die beiden generierten AX.25-UI-Frames wurden dem AX.25-Pfad zugeordnet. Typ, PID und `HELLO ZEPHPACKET` blieben erhalten. Falsche PHY-CRC und eine invertierte FCS-Bitposition wurden abgewiesen. LeakSanitizer war deaktiviert. Dieser Nachweis bleibt Host-Evidenz.


## Gezählte Heltec-Empfangsprobe mit externer Referenz

Die praktische RX/CAD-Prüfung verwendete den Fix `ff72c2f` als Empfänger und einen separat gebauten Heltec-Referenzsender. Esptool 5.6.0 bestätigte Bootloader und signierte Referenz-App. Der Host löste die elf nummerierten, im Laborimage eingebauten Frames einzeln aus. Der Abgleich verwendete die erwarteten MeshCore-Rohbytes aus BLE `PUSH_CODE_LOG_RX_DATA` und die AX.25-UI-Nutzlast, Adressen, Via-Angabe und CRC-/FCS-Marker aus UART. Der Direct-RX-Zähler und die CAD-/TX-Zustände wurden separat über den gepinnten Companion erfasst. [Ergebnis](phase2-zephyr/HELTEC_ACCEPTANCE.md#gezählte-empfangsprobe-mit-zwei-heltec-v3)

Die privaten Originale, die Quellen des isolierten Laborprogramms und die Firmware-Prüfsummen wurden für die Übergabe gesichert. Die Testfolge enthielt fünf MeshCore-RAW-, fünf gültige AX.25-UI-Frames und eine ausgesendete negative FCS-Variante. Sie belegt die Zustellung der zehn erwarteten Vektoren unter der beobachteten CAD-Last. Die negative Beobachtung weist keine separate PHY-Annahme von B01 nach.
