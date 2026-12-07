# Projektstand

Stand 7. Dezember 2026. **1A und Baseline 0A sind freigegeben. Arbeitspaket 1B ist umgesetzt und auf dem Host geprüft.** Die beiden zusätzlichen Heltec-V3-ZInkCore-Transport-Baselines sind gebaut und vermessen. Geräte- und Client-Abnahmen stehen aus. [Evaluierung](Evaluierung/README.md)

## Wiedereinstieg

1. **Nächster Roadmap-Schritt 2:** Radio Manager und Airtime-Admission im Fake-Radio prüfen. Bei der RX-Integration muss positive PHY-Integrität vorliegen. Nur ein eindeutiges 1B-Ergebnis erlaubt die Übergabe an genau einen Stack. Die Protokoll- und Zustandsprüfung bleibt dort verbindlich.
2. In Phase 3 die getrennten Heltec-Baselines als Vergleich für die primären Dual-Companion-Profile verwenden und die MeshCore-Clientverträge, gleichzeitige AX.25-Nutzung und Laufzeitreserven prüfen. [Roadmap](ROADMAP.md) · [Buildmatrix](docs/RESOURCE_BUDGET.md#heltec-v3-buildmatrix)

## Arbeitspaket 1B

Der C99-Klassifikator prüft die PHY-Freigabe, die Protokollkandidaten und die Wirestruktur. Er liefert ein Ergebnis mit Diagnosecode. Ablehnung, unbekannter Kandidat oder Mehrdeutigkeit liefern keinen Protokollselektor. Die Bibliothek hat keine Dispatch-, Radio- oder TX-Schnittstelle. Für MeshCore endet die Prüfung an der sichtbaren Wirestruktur. Authentifizierung, Entschlüsselung, Routing und Sitzungszustand gehören in die spätere Integration. [API](include/zephpacket/classify.h) · [Wireprofil](docs/PROTOCOLS.md#passive-klassifikation-in-1b)

| Prüfung | Ergebnis |
| --- | --- |
| Linux x86_64, GCC 14.2.0, C99 Release mit `-Werror` | 5/5 CTest. 256 erste Bytes ergeben 36 AX.25-Präfixe, 64 MeshCore-Präfixe, 156 unbekannte und keine Überschneidung. Die 12 gültigen AX.25-Vektoren und das synthetische MeshCore-Korpus `v1b.1` mit 49 Vektoren prüfen Sollklassen, Typen, Routen, Größen und Diagnosecodes. |
| Beschädigte und abgeschnittene Frames | 3.736 AX.25- und 6.768 MeshCore-Einzelbitmutationen. Bei negativer PHY-Integrität immer Verwerfung. Die AX.25-Mutationen der Referenzframes scheitern auch ohne PHY-Fehler am FCS bzw. an der Klassifikation. Abgeschnittene Referenzframes, Überlängen und gültige AX.25-FCS bei unzulässigen Adressen oder Controls werden geprüft. |
| FCS-Überschneidung | Ein zufälliger und ein gezielt erzeugter AX.25-FCS-Treffer bleiben bei strukturell gültigem MeshCore-Payload MeshCore. Ein unbekannter MeshCore-Typ mit passender FCS bleibt verworfen. |
| Deterministisches Fuzzing und Sanitizer | 300.000 Eingaben je Lauf mit Seeds `0x1b25a5f1`, `0x83a281f3`, `0xc974013d`. Zufallsdaten von 0 bis 512 B, Trunkierungen, variierte Vektoren mit und ohne neu berechnete FCS und AX.25-Decode/Encode-Rundlauf. Separater Debug-Build mit ASan/UBSan 5/5. LeakSanitizer war deaktiviert. Der Bibliotheksbuild mit `-DBUILD_TESTING=OFF` bestand separat ohne Python. |
| ZInkCore-Regression am Baseline-Pin | `python3 zephcore/scripts/board_manifest.py check` 47 Manifeste, 0 Fehler. `python3 tests/run.py run` 268/268, einschließlich Dispatcher-Tests. Die Prüfsummen aller acht 0A-Imageartefakte stimmen. |
| Ressourcenmessung | ESP32-S3-Objekt zusätzlich zum Codec 628 B Code, Literale und Konstanten. Statischer Klassifikator-Stackframe 128 B. Linux-Hostbenchmark von 6,6–8,3 ns für Abweisung und MeshCore bis 2,23 µs für den 255-B-AX.25-Frame. [Messwerte und Grenzen](docs/RESOURCE_BUDGET.md#klassifikator-1b) |

Prüfstand ist ZephPacket-Arbeitsbaum auf Basis `b255d03` mit 1B-Änderungen. Die folgenden Befehle reproduzieren die Hosttests ab Repository-Wurzel.

```bash
cmake -S . -B /tmp/zephpacket-1b-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror
cmake --build /tmp/zephpacket-1b-release
ctest --test-dir /tmp/zephpacket-1b-release -V
cmake -S . -B /tmp/zephpacket-1b-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS=-Werror -DZEPHPACKET_SANITIZERS=ON
cmake --build /tmp/zephpacket-1b-asan
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/zephpacket-1b-asan --output-on-failure
```

Die aktuelle Präfixmatrix macht Mehrdeutigkeit mit dem gepinnten Profil unerreichbar. Sie ersetzt bei einer neuen Profilversion keine erneute Prüfung. Fehlende PHY-Integrität sperrt beide Protokolle auch dann, wenn Bytes zufällig die Syntax einer Klasse erfüllen. Firmware-Einbindung, Stack-Hochwasserstände, Gerätelaufzeit, HF und Anwenderabnahme wurden in 1B nicht geprüft.

## Heltec V3 mit getrennten Transporten

Zwei isolierte ZInkCore-Sysbuilds bestätigen bei je **120 Kontakten** gegenüber dem kombinierten 0A-Image die Einsparungen **87.368 B DRAM und 372.464 B Flash** für BLE und **46.808 B DRAM und 147.152 B Flash** für Wi-Fi. Bei BLE entfallen 28.672 B der DRAM-Differenz auf den kleineren System-Heap. Beim Wi-Fi-Profil aktiviert der gepinnte Stand durch Abschalten von Bluetooth seinen UART-Companion. Die ausgewiesene Einsparung enthält dessen Kosten. [Vergleich und Linker-Nachweis](docs/RESOURCE_BUDGET.md#heltec-v3-transport-baselines) · [Buildbefehle und Artefakte](docs/baseline/README.md#heltec-v3-transport-baselines)

## Arbeitspaket 1A

Die C99-Bibliothek kodiert und dekodiert vollständige AX.25-LoRa-Frames mit FCS. Sie erkennt die aktive Modulo-8-Teilmenge, prüft Rufzeichen, SSID-Bits, Endbit, Via-Grenze, Control und PID und liefert typisierte Fehler. Der Decoder referenziert die Info-Bytes im originalen Puffer. Der Encoder kann diese Bytes im selben Puffer erneut kodieren. API und Implementierung sind Zephyr-, Hardware- und Transport-unabhängig und benötigen keinen Heap. MIT und die Herkunft der eigenen Spezifikationsableitungen und synthetischen Testdaten sind dokumentiert. [API](include/zephpacket/ax25.h) · [Profil](docs/PROTOCOLS.md#codec-api-in-1a) · [Herkunft](docs/LICENSING.md#herkunft-des-codecs-und-der-vektoren-aus-1a)

| Prüfung | Ergebnis |
| --- | --- |
| Linux x86_64, GCC 14.2.0, C99 Release, `-Werror` | 2/2 CTest-Tests. Der Codec-Test enthält 12 gültige und 19 ungültige Golden-Frames, alle 36 Zielzeichen, alle 128 I-Control-Kombinationen sowie FCS-Bitfehler, Puffergrenzen und überlappende Info-Bytes. Der zweite Test vergleicht die Golden-Datei bytegenau mit dem unabhängigen Python-Generator. |
| Linux x86_64, GCC 14.2.0, Debug, ASan/UBSan | 2/2 CTest-Tests bei `detect_leaks=0`. LeakSanitizer brach mit aktivierter Leckprüfung wegen der ptrace-Umgebung ab. Adress- und Undefined-Behavior-Prüfungen waren aktiv. |
| Isolierter C99-Objektbuild `-Os -fstack-usage` | x86_64: 1.436 B `.text`, 72 B `.rodata`, 0 B `.data/.bss`. Cortex-M4/Thumb mit GCC 14.3.0: 1.080 B `.text`, 18 B `.rodata`, 0 B `.data/.bss`. Die einzigen undefinierten Symbole im ARM-Objekt sind Standard-C-Speicherfunktionen. |
| Speichervertrag | `sizeof(ax25_frame)=104 B` auf x86_64. GCC meldet für Decode/Encode im Einzelobjekt statische Stack-Frames von 176/80 B auf x86_64 und 144/40 B auf Cortex-M4. Dazu kommen Aufruferpuffer und die Stackkosten aufgerufener Funktionen. Das sind keine Firmware-Linkerwerte oder Stack-Hochwasserstände. |

Reproduktion mit `cmake -S . -B /tmp/zephpacket-host -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror`, dann `cmake --build /tmp/zephpacket-host` und `ctest --test-dir /tmp/zephpacket-host --output-on-failure`. Für Sanitizer ein separates Verzeichnis mit `-DZEPHPACKET_SANITIZERS=ON -DCMAKE_BUILD_TYPE=Debug` konfigurieren und `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1` für CTest setzen, wenn LeakSanitizer unter dem Runner nicht verfügbar ist.

## Baseline 0A

Gepinnt sind ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` und Zephyr `add26c03d61f469481fefca6256da82a3aff831a`. Die App stammt aus einem Git-Archiv des Pins, die geklonten Module aus sauberen Revisionen und der Patchsatz aus ZInkCore. ZInkCore-Hostsuite `python3 tests/run.py run` **268/268**, Boardmanifest **47/47**. Alle sechs App-Builds für Heltec V3, ThinkNode M1 und T1000-E als Companion und Repeater bestanden. Die Buildbefehle, Linkerwerte, Image-Hashes und aufgelöste West-Liste liegen im [Baseline-Verzeichnis](docs/baseline/README.md). Der Heltec-V3-Companion mit den bisherigen BLE-/Wi-Fi-Defaults belegt laut Linker 379.808 von 380.672 B DRAM bei 120 MeshCore-Kontakten. Die Differenz von 864 B ist keine Laufzeitreserve und stützt die Priorisierung getrennter Builds. M1 und T1000-E behalten in der Baseline je 350 Companion-Kontakte.

Der reine Bibliotheksbuild mit `-DBUILD_TESTING=OFF` bestand separat ohne Python-Suche. Die Hosttests des Codecs und die Firmware-Baseline sind getrennte Nachweise. Die ZInkCore-Referenzen enthalten den neuen AX.25-Codec nicht. Es gab keine Funkübertragungen oder Änderungen in produktiven Firmware-Repositories.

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
| AX.25-Legacy-Interop | 1A setzt sechs Via-Felder, beide reservierten Bits und einen bytegetreuen PID-Escape um. Die Funkinteroperabilität mit unveränderten Peers und Unterstützung weiterer Controls bleiben später zu prüfen. |
| Dienste auf einem Board | Primär getrennte Heltec BLE-/Wi-Fi-Builds mit gleichzeitigem Zugriff auf beide Protokolle je Haupttransport. USB-Zuordnung und tatsächliche Ressourcen je Board messen. Die kombinierte Variante ist eine spätere Option ohne verpflichtende Abnahme. |
| XPacket und COM-Bridge | Direkt über USB/Serial qualifizieren. Bridge gesondert nach Clientbedarf, Framing und Latenz bewerten. |
| Intelligentes Routing und NET/ROM | Modell, Nutzen, Overhead und Interoperabilität sind Forschungsfragen der Phase 6. Aktive Routing-/Messframes brauchen einen eigenen ADR und eine HF-Freigabe. |
