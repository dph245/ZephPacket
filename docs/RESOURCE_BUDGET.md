# Ressourcenbudget

## Baseline und Zielgrenzen

Die Zahlen sind **vorgeschlagene Entwicklungsbudgets** für inkrementelle Kosten gegenüber dem jeweiligen MeshCore-only-Baseline-Build mit identischen Optionen. Sie sind weder freie Speichermengen noch bereits gemessene ZephPacket-Werte. Die AX.25-only-Profile bekommen zusätzlich eine eigene absolute Messung mit demselben Board und denselben Transportschichten. Grenzen anhand reproduzierter Baseline-Maps in 0A präzisieren und mit den Kandidaten- und Lastmessungen bestätigen. Bei Überschreitung Funktionskombination oder Umsetzung offen neu entscheiden.

| Board und Rolle | Bekannter Stand | Erstbudget für Dual-Profil | Startkonfiguration |
| --- | --- | --- | --- |
| Heltec V3 Companion | ESP32-S3/SX1262 ohne PSRAM. Historisches Wi-Fi-plus-BLE-Boardprofil mit 120 Kontakten und ca. 2 KiB freier DRAM laut Board-Konfiguration. | Ziel Δ ≤ 16 KiB fest reservierter RAM und ≤ 96 KiB App-Flash beim ersten Dual-Profil mit einem AX.25-Transport. Kombinierte Wi-Fi-/BLE-Variante nur mit eigens belegter Gesamtrechnung und ausreichender Mindestreserve. | Je ein primärer Dual-Build mit BLE oder Wi-Fi. In jedem Build beide Funkprotokolle über den Haupttransport gleichzeitig bedienen. USB/Serial kann je nach Board separat hinzukommen. |
| ThinkNode M1 Companion | nRF52840/SX1262, historisch 503.624 B Flash und 226.272 B statischer RAM. 350 Kontakte im betrachteten Build. Display benötigt laut Board-Konfiguration zusätzlich Heap. | Ziel Δ ≤ 12 KiB fest reservierter RAM und ≤ 64 KiB App-Flash. | USB oder BLE als AX.25-Dienst, 1 Link mit MAXFRAME 1, kleine PACLEN und wenige gleichzeitige Verbindungen. |
| SenseCAP T1000-E Companion | nRF52840/LR1110, historisch 218.080 B statischer RAM im Pager-Build. 350 Kontakte im betrachteten 0.2.6-Build. | Ziel Δ ≤ 12 KiB fest reservierter RAM und ≤ 64 KiB App-Flash. | USB oder BLE als AX.25-Dienst, 1 Link mit MAXFRAME 1. LR1110-spezifische Treiber-/Arbeitsqueue-Kosten getrennt messen. |
| Heltec V3, M1, T1000-E als Repeater | Bestehende Repeater-Builds. Historisch M1 301.064 B Flash und 92.060 B statischer RAM. | Ziel Δ ≤ 12 KiB fest reservierter RAM und ≤ 64 KiB App-Flash. | MeshCore-Routing plus begrenzter AX.25-Digi-Cache und Digi-TX-Queue. AX.25-Linkkanäle und Host-L2 entfallen in der Grundrolle. |
| Passiver Observer, später | Eigene Rolle pro Board erforderlich. | Ziel Δ ≤ 8 KiB fest reservierter RAM für Beobachtungspools und Metadaten ohne zusätzlichen Netzwerkstack. | TX-frei. Begrenzte Raw-/Event-Queues und Zähler für verworfene Diagnosen. |

**Abnahmegrenzen.** Absolute Grenzwerte ergeben sich aus dem kleineren App-/OTA-Slot und der realen allocierbaren RAM-Region je Board. Als vorläufiges Ziel unter definierter Worst-Case-Last mindestens 4 KiB freier Heap im knappen internen Heap-Pool, bei ESP32 zusätzlich maximale zusammenhängende Allokation über der größten noch benötigten Allokation. Je erfasstem Thread mindestens 20 % Stackreserve. Builds mit mehreren Heaps, statischen Pools oder ohne konfigurierten allgemeinen Heap benötigen äquivalent ausgewiesene Reserven pro Speicherregion. Funkempfang, MeshCore-Kontaktlimit und vollständige Log-/Transport-Funktion gehören in die gleiche Messung. Die historischen Werte stammen aus verschiedenen Builds und sind nicht als einheitliche freie Reserve verrechenbar. [Baselines der Hardware-Evaluierung](../Evaluierung/README.md#anwendung-und-hardware)

## Heltec V3 Buildmatrix

| Profil | Funkprotokoll | Rolle | Hosttransporte | Abnahmestatus |
| --- | --- | --- | --- | --- |
| Dual-Companion BLE | MeshCore und AX.25 | Companion | BLE für beide Dienste. Wi-Fi-Stack aus. USB/Serial optional. | Primäres Ziel |
| Dual-Companion Wi-Fi | MeshCore und AX.25 | Companion | Wi-Fi/TCP für beide Dienste. Bluetooth-Stack aus. USB/Serial optional. | Primäres Ziel |
| Dual-Companion BLE plus Wi-Fi | MeshCore und AX.25 | Companion | BLE und Wi-Fi gleichzeitig. USB/Serial optional. | Optional. Erst nach voller Integration und Lastnachweis qualifizieren. |
| Protokoll- und Rollenregression | MeshCore-only, AX.25-only, Dual je nach Rolle | Companion oder Repeater | Ein freigegebener Board-Transport oder lokale Administration, je Rolle | Basisprofile aus der [Architektur](ARCHITECTURE.md#build--und-betriebsprofile) |

Den BLE-Kandidaten mit einer passenden BLE-MeshCore-Baseline, den Wi-Fi-Kandidaten mit der Wi-Fi-MeshCore-Baseline vergleichen. Für beide Hauptprofile gelinkte und weggelassene Transportkomponenten, Kontaktgrenze, App-/OTA-Slot, internen RAM, Heap-Reserve und Stack-Hochwasserstände nachweisen. Verfügbarkeit beider logischer Dienste gleichzeitig prüfen. Die getrennten Heltec-Profile behalten 120 Kontakte. Eine Erhöhung ist eine optionale Optimierung nach integrierter Last- und Reservemessung. Ein kombiniertes Profil wird nur freigegeben, wenn es die Kontaktgrenze, die AX.25-Funktionalität und die betrieblichen Reserven vollständig wahrt. Scheitert der Nachweis, gelten die separaten Profile weiter.

## Radio Manager Phase 2

Ein Manager enthält acht Auftragsplätze mit je 255 B Nutzdatenpuffer, zwei Bandkonten mit je 64 Zeitabschnitten zu insgesamt 768 B pro Konto sowie Status und Treibervertrag. Er benötigt weder Heap noch globale veränderliche Daten. Die Ergebnisse nutzen die Auftragsplätze. Pro Pump-Aufruf durchsucht der Kern höchstens acht Auftragsplätze je Suchlauf und 64 Einträge im aktuellen Band für die Admission.

| Ziel / Compiler | `sizeof(zp_radio)` | Auftragsplatz | GNU-`size` Textgruppe des Objekts | Größter gemeldeter Stackframe |
| --- | ---: | ---: | ---: | ---: |
| Linux x86_64, GCC 14.2.0 | 4.672 B | 368 B | 5.759 B | 96 B statisch |
| Cortex-M4/Thumb, Zephyr SDK 1.0.1, GCC 14.3.0 | 4.504 B | 352 B | 4.308 B | 128 B statisch |
| ESP32-S3/Xtensa, Zephyr SDK 1.0.1, GCC 14.3.0 | 4.632 B | 368 B | 4.522 B | 112 B statisch |

Gegenüber `8782a56` kosten die beiden CAD-Dauergrenzen auf allen drei Zielen je 8 B pro Instanz. Die Textgruppe wächst auf x86_64 um 590 B, auf Cortex-M4 um 304 B und auf ESP32-S3 um 350 B. Auftragsplätze und Bandkonten behalten ihre Größe. Die synchronisierte IRQ-Ablage liegt beim Adapter. Der Manager hält beim Abholen einen Ereignisdatensatz auf dem Stack.

Einzelobjekt `radio.o` mit `gcc -Os -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror -fstack-usage -ffunction-sections -fdata-sections -I include -c src/radio/radio.c -o radio.o`, für Cortex-M4 zusätzlich `-mcpu=cortex-m4 -mthumb`. Die Größe der Typen stammt aus separat kompilierten Symbolen mit Arraylänge `sizeof(Typ)`, gelesen per `nm -S --radix=d`. `size radio.o` meldete für `.data` und `.bss` jeweils null. Stackframes stammen aus der jeweiligen `.su`-Datei. Gesamtstack des Executors, Treiberaufrufe und I/O-Puffer sowie tatsächlich gelinkter Flash- und RAM-Bedarf sind erst am Firmware-Kandidaten messbar.

## Heltec V3 Transport-Baselines

Gemessen am gleichen ZInkCore-/Zephyr-Pin für `heltec_wifi_lora32_v3/esp32s3/procpu` mit MCUboot-Sysbuild und Xtensa-GCC 14.3.0. Alle Werte in Byte. Die DRAM-Differenz ist der Nettogewinn des jeweils aufgelösten Profils.

| App-Profil | FLASH | Ersparnis FLASH | DRAM | Ersparnis DRAM | Platz bis 380.672 B DRAM | IRAM | Kontakte |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0A BLE + Wi-Fi | 1.026.500 | 0 | 379.808 | 0 | 864 | 93.768 | 120 |
| BLE ohne Wi-Fi | 654.036 | 372.464 | 292.440 | 87.368 | 88.232 | 91.136 | 120 |
| Wi-Fi ohne Bluetooth | 879.348 | 147.152 | 333.000 | 46.808 | 47.672 | 71.868 | 120 |

- **BLE** enthält BLE-Companion, Zephyr-Bluetooth-Host und Espressif-Controller (`libbtdm_app.a`). Wi-Fi-Treiber, Zephyr-Netzwerk/IP und TCP-Companion sind deaktiviert. Das ESP-HAL übergibt `libnet80211.a` weiterhin als Archiv an den Linker. Kein Mitglied daraus belegt eine Sektion im BLE-Image. Der System-Heap sinkt von 73.728 B auf den übernommenen 45.056-B-Default. Nach Abzug dieser 28.672 B verbleiben 58.696 B Differenz in der restlichen DRAM-Belegung.
- **Wi-Fi** enthält Espressif-Wi-Fi mit `libnet80211.a`, Zephyr-Netzwerk/IP und TCP-Companion auf Port 5000. Der Bluetooth-Host, der Controller und der BLE-Companion fehlen im Link. Der gepinnte UART-Companion wird als Folge von `BT=n` zusätzlich gelinkt. Der System-Heap bleibt bei 73.728 B. Die 46.808 B enthalten die Kosten des UART-Defaults. Native USB CDC-ACM ist in keinem der drei Profile aktiv.
- **Gemeinsame Grenzen** sind 120 Kontakte und 256 Einträge in der Offline-Queue. Das ELF-Symbol `companion_mesh` belegt jeweils 76.528 B. Primär- und OTA-Slot bleiben in App und MCUboot je 3.956.736 B. Die signierten App-Images messen 1.026.668 B, 654.204 B und 879.516 B. Die FLASH-Spalte stammt aus der App-Linkerregion. Der Slotvergleich bezieht sich auf das signierte Image. IRAM und DRAM des ESP32-S3 teilen sich anteilig physischen Speicher. Die ausgewiesenen Einsparungen sollten daher nicht addiert werden.

Die getrennten Builds schaffen bei erhaltenem Kontaktlimit mehr Spielraum für die Dual-Integration. Die ausgewiesene Differenz zur Linkergrenze belegt weder freien Laufzeit-Heap noch Stackreserve. UART, BLE und Wi-Fi wurden nur gebaut und im ELF geprüft. Gerätefunktion, AX.25-Integration und Reserven unter gleichzeitiger Last stehen aus. [Reproduktion](baseline/README.md#heltec-v3-transport-baselines) · [Kconfig-, Map- und ELF-Auszüge](baseline/heltec-v3/link-evidence.txt)

## Klassifikator 1B

Einzelobjekte ohne LTO, mit GCC `-std=c99 -Os -fstack-usage -fcallgraph-info=su`. Cortex-M4 mit `-mcpu=cortex-m4 -mthumb`. Host GCC 14.2.0, beide SDK-Cross-Compiler 14.3.0. Angaben in Byte.

| Ziel | Klassifikator `.text` / `.literal` / `.rodata` | `.data` / `.bss` | Statischer Stackframe Klassifikator | Stack-Frames auf dem AX.25-FCS-Pfad |
| --- | ---: | ---: | ---: | ---: |
| Linux x86_64 | 674 / 0 / 64 | 0 / 0 | 160 | 344 = 160 + 176 + 8 |
| Cortex-M4 Thumb | 458 / 0 / 0 | 0 / 0 | 112 | 268 = 112 + 144 + 12 |
| ESP32-S3 Xtensa | 560 / 4 / 64 | 0 / 0 | 128 | 304 = 128 + 144 + 32 |

Die letzte Spalte summiert die Compiler-Stackframes von Klassifikation, Decode und FCS. Sie schließt Aufrufer, Eingabepuffer, C-Library-Helfer, Interrupts und auf Xtensa mögliche Register-Window-Spills aus. Die Klassifikation benötigt keinen Heap. Im ESP32-S3-Einzelobjekt bringt der separat gemessene bestehende Codec zusätzlich 1.140 B `.text`, 8 B `.literal` und 72 B `.rodata` mit. Firmware-Linkerwerte und Stack-Hochwasserstände bleiben für die Integration offen.

Linux x86_64 auf Intel Core i7-14700, GCC 14.2.0 `-Os`, monotone Uhr, Median und Spannweite aus fünf Durchläufen je 1.000.000 Aufrufe. Die jeweils gleichen Daten pro Messreihe halten Cache und Sprungvorhersage warm. Die Zeitwerte gelten für diesen Host.

| Eingabe | Median | Spanne |
| --- | ---: | ---: |
| PHY-Fehler | 6,8 ns | 6,7–7,4 ns |
| Unbekanntes Präfix | 6,6 ns | 6,5–6,8 ns |
| MeshCore ACK | 8,1 ns | 8,0–8,1 ns |
| MeshCore maximal, 254 B | 7,8 ns | 7,8–7,9 ns |
| MeshCore TRACE | 8,3 ns | 8,3–8,4 ns |
| AX.25 RR, 17 B | 154,2 ns | 153,7–155,5 ns |
| AX.25 UI, 255 B | 2.225,1 ns | 2.219,1–2.226,9 ns |

Reproduktion ab Repository-Wurzel. Für die Objektmessung je Ziel `rx_cc` und die zugehörigen Binutils wählen und gegebenenfalls die angegebenen CPU-Flags ergänzen. Für den Hostbenchmark die Host-Objekte ohne LTO verwenden.

```bash
rx_cc=gcc
rx_measure=$(mktemp -d)
"$rx_cc" -std=c99 -Os -fstack-usage -fcallgraph-info=su -Iinclude \
  -c src/rx/classify.c -o "$rx_measure/classify.o"
"$rx_cc" -std=c99 -Os -fstack-usage -fcallgraph-info=su -Iinclude \
  -c src/ax25/ax25.c -o "$rx_measure/ax25.o"
size -A "$rx_measure/classify.o" "$rx_measure/ax25.o"
cat "$rx_measure/"*.su
nm -u "$rx_measure/classify.o"
gcc -std=c99 -Os -Werror -Wall -Wextra -Wpedantic -Wconversion -Iinclude \
  tests/rx/bench_classify.c "$rx_measure/classify.o" "$rx_measure/ax25.o" \
  -o "$rx_measure/bench_classify"
"$rx_measure/bench_classify"
```

## Puffer und Eigentum

- Ein fester Pool für neue Funkpayloads mit ausrichtungsbereinigten Blöcken für maximal 255 Nutzbytes, plus getrennte Deskriptoren. Als Startannahme 16 Blöcke à 256 B (4 KiB Payloads), davon vier für RX und zwei für Kontroll-/Antwortverkehr reserviert. RX/ACK-Reservierung, per-Protokoll-Limits und faire Nutzung gemeinsam testen. Den bestehenden MeshCore-Pool über Handles oder eine kontrollierte Kopie anbinden, bis die Baseline eine sichere Zusammenführung belegt.
- Als Startwerte bei einem AX.25-Companion höchstens acht offene TX-Aufträge und vier RX-Einträge, mit engerer Per-Service-Quote. AX.25-L2 hält Fenster als Deskriptoren zu vorhandenen Payloads. Poolgrößen gemeinsam mit höchster gleichzeitig erlaubter Last konfigurieren. Ein volles TX-Fenster darf die reservierten RX- und Kontrollslots nicht aufbrauchen.
- DMA-/Treiber-Constraints und lange L2-Retry-Aufbewahrung jeweils bilanzieren. Eine Kopie am DMA- oder Langzeit-Besitzwechsel ist zulässig, wenn sie im Worst Case budgetiert wird. Referenzzählung nur dort verwenden, wo mehrere Leser einen Puffer tatsächlich halten müssen. Langsame Transportleser erhalten kleine eigene Puffer oder verwerfen Diagnoseereignisse.
- Zephyr-Slabs oder statische Arrays und begrenzte Queues verwenden. Heap-Allokationen im Framepfad sind kein Standard. USB/TCP/BLE-Frontends teilen Infrastruktur, soweit Besitz und Lebensdauer eindeutig bleiben. Fehlende Ressourcen führen zu definiertem Backpressure, Ablehnung oder einem Diagnose-Drop. Kein Verdrängen bestehender Kontakte. [Zephyr Memory Slabs](https://docs.zephyrproject.org/latest/kernel/memory_management/slabs.html)

## Messprotokoll

Pro Boardrevision und Rolle Baseline und Kandidat mit identischem West-Manifest, SDK, Kconfig, Transport- und Flash-Layout bauen. Größen je Sektion, App-/Boot-/OTA-Slots, interne und externe Heap-Regionen, Stackreservierung und Threads erfassen. Mit maximaler Kontaktzahl, belegten AX.25-Fenstern, vollem Digi-/Monitoring-Pfad, gleichzeitigen Host-Verbindungen, Reconnects, CAD-busy und Speicherfehlern messen. Heap-Minimum, größte zusammenhängende Allokation, Stack- und Pool-Hochwasserstände, Dauer der Last sowie alle Zähler und Drops dokumentieren. Idle-RX, aktiven Verkehr und RX-Duty separat für Energie messen. Fehlende Messwerte heißen offen. Bei Zielkonflikten zuerst Puffer, Nebenfunktionen und Transportsummen prüfen. Änderungen an bestehenden Kontaktlimits, Rollen oder Speicherformaten erfordern eine sichtbare Entscheidung und Regressionsnachweis.

## Isolierte Zephyr-Kandidaten Phase 2

Gepaarter Vergleich mit den vier passenden 0A-Companion-Baselines. Flash und RAM sind belegte Linkerregionen in Byte. Heltec bezeichnet `FLASH` und `dram0_0_seg` in der App, bei erhaltenem MCUboot-Sysbuild. Das optionale kombinierte Heltec-Profil war außerhalb dieses Laufs.

| Board und Transport | Baseline Flash / RAM | MeshCore-only Flash / RAM | Dual Flash / RAM | Delta Dual Flash / RAM |
| --- | ---: | ---: | ---: | ---: |
| M1 BLE/USB | 503.872 / 226.272 | 505.532 / 228.768 | 505.596 / 228.768 | +1.724 / +2.496 |
| T1000-E BLE/USB | 386.156 / 218.080 | 387.972 / 220.640 | 388.020 / 220.640 | +1.864 / +2.560 |
| Heltec V3 BLE | 654.036 / 292.440 | 654.244 / 294.664 | 654.244 / 294.664 | +208 / +2.224 |
| Heltec V3 Wi-Fi | 879.348 / 333.000 | 879.540 / 335.904 | 879.540 / 335.904 | +192 / +2.904 |

| Board und Transport | Konfigurierter Systemheap Baseline und Kandidat | Libc-Arena Baseline → Kandidat | Kontaktlimit |
| --- | ---: | ---: | ---: |
| M1 BLE/USB | 6.144 B | automatisch, Laufzeit offen | 350 |
| T1000-E BLE/USB | 2.048 B | automatisch, Laufzeit offen | 350 |
| Heltec V3 BLE | 45.056 B | 106.668 → 104.444 B laut Linkersymbol | 120 |
| Heltec V3 Wi-Fi | 73.728 B | 66.108 → 63.204 B laut Linkersymbol | 120 |

`candidate` belegt im ELF 4.672 B für Cortex-M4 und 4.800 B für ESP32-S3. Das Symbol umfasst Manager, Zephyr-Timer, Semaphor, Capture-Ablage und Offline-Zustand. Die neuen Komponenten allozieren keinen Heap. Die passive Variante spart den TX-Warte-Stack aus der Baseline ein (2.112 B mit Schutz auf Cortex-M4 und 2.048 B auf ESP32-S3). Sie legt keinen neuen Thread-Stack an. Die konfigurierte Main-Stackgröße bleibt 6.144 B, die System-Workqueue 4.096 B. Die dedizierten DIO-Workqueues belegen weiter 2.624 B auf Cortex-M4 beziehungsweise 2.560 B auf ESP32-S3. Der LR1110-Wedge-Watchdog-Stack bleibt bei 1.088 B. Die vollständige aktive Integration braucht eine neue Stack- und Ressourcenmessung. Es liegen keine Laufzeit-Hochwasser- oder Heap-Tiefstandsmessungen vor.

Die normalisierten Kconfig-Zeilen stimmen beim Heltec mit den Baselines überein. Im gemeinsamen West-Cache melden die nRF-Builds zusätzlich drei Blob-/Taint-Flags, weil Espressif-Blobs vorhanden sind. Kontakte, Heapkonfiguration, Funk- und Transportoptionen sind gleich. Zyklus- und Zeitvergleiche der physischen Hardware folgen im Geräteprüfschritt. [Linker- und ELF-Auszüge](phase2-zephyr/link-evidence.txt) · [16 Image-Hashes](phase2-zephyr/artifacts.sha256)

## MeshCore-RX-Nachprüfung

Acht Companion-Pristine-Builds mit demselben ZInkCore-/Zephyr-Pin, dem Zephyr SDK 1.0.1 und den Baseline-Transportfragmenten aus dem ersten Review-Lauf. Die Werte zeigen belegte Linkerregionen in Byte. Bei Heltec sind es die App-Regionen `FLASH` und `dram0_0_seg`.

| Board und Transport | Baseline Flash / RAM | MeshCore-only Flash / RAM | Dual Flash / RAM | Delta Dual Flash / RAM |
| --- | ---: | ---: | ---: | ---: |
| M1 BLE/USB | 503.872 / 226.272 | 505.484 / 228.768 | 505.532 / 228.768 | +1.660 / +2.496 |
| T1000-E BLE/USB | 386.156 / 218.080 | 387.924 / 220.640 | 387.956 / 220.640 | +1.800 / +2.560 |
| Heltec V3 BLE | 654.036 / 292.440 | 654.244 / 294.664 | 654.244 / 294.664 | +208 / +2.224 |
| Heltec V3 Wi-Fi | 879.348 / 333.000 | 879.540 / 335.904 | 879.540 / 335.904 | +192 / +2.904 |

Gegenüber dem ersten passiven Review-Build sinkt der Flash-Verbrauch auf M1 und T1000-E um 48 B in MeshCore-only und 64 B in Dual. Die RAM-Belegung ist in allen Profilen gleich wie im ersten Review-Build. Der korrigierte Übergabepfad arbeitet mit dem vorhandenen RX-Ring und dem Dispatcher-Puffer. Konfigurierte Heaps, Stacks, Transportoptionen und die Kontaktlimits von 350 auf M1/T1000-E bzw. 120 auf Heltec sind gegenüber der jeweiligen Baseline gleich. Die Kconfig-Unterschiede auf nRF betreffen die drei Espressif-Blob-/Taint-Flags des West-Arbeitsbereichs. [Linker-, ELF- und Kconfig-Auszüge](phase2-zephyr/rx-link-evidence.txt) · [16 Image-Hashes](phase2-zephyr/rx-artifacts.sha256)

Die statischen Linkerwerte in dieser Tabelle belegen den passiven Stand.

## Adapter-Reviewstand gegen die passive Freigabe

Acht Pristine-Builds im isolierten West-Arbeitsbereich. Referenz ist `phase2-passive-reviewed` auf `ab8f42d5e9d0664b9ac48f818db0044dc056a501`. Die Tabelle zeigt belegte App-Regionen in Byte. Die Deltas gelten für die Geräte-Builds mit geschlossenem TX-Einstieg.

| Board und Transport | MeshCore-only Flash / RAM | Dual Flash / RAM | Delta je Profil Flash / RAM |
| --- | ---: | ---: | ---: |
| M1 BLE/USB | 505.484 / 228.768 | 505.532 / 228.768 | 0 / 0 |
| T1000-E BLE/USB | 387.924 / 220.640 | 387.956 / 220.640 | 0 / 0 |
| Heltec V3 BLE | 654.244 / 294.664 | 654.244 / 294.664 | 0 / 0 |
| Heltec V3 Wi-Fi | 879.540 / 335.904 | 879.540 / 335.904 | 0 / 0 |

Die zwölf App-Artefakte (inklusive nRF-UF2) sind bytegleich mit den [gespeicherten Referenz-Hashes](phase2-zephyr/rx-artifacts.sha256). Auf M1 und T1000-E bleiben es je 350 Kontakte, auf Heltec 120. Der Simulatoradapter ist ausschließlich Teil der Zephyr-Tests. Für eine spätere Gerätebindung stehen Objektgrößen, Stack-Hochwasser und Heap-Tiefstand unter Last aus.

Die vier Heltec-Bootloader des ersten Neubaus haben andere SHA-256-Werte als die archivierten MCUboot-Binärdateien. Der Espressif-Code `modules/hal/espressif/zephyr/common/soc_init.c` bettet den Kompilierzeitpunkt ein. Die vier neuen MCUboot-Images unterschieden sich untereinander im Zeitstempel und im angehängten ESP-Image-SHA-256. Im Paarvergleich mit den Referenzquellen und `SOURCE_DATE_EPOCH=1796601600 TZ=UTC` waren alle vier Heltec-App-/MCUboot-Paare und die zugehörigen Kconfig-Dateien bytegleich. Die ELF-Symboltabellen aller acht Apps enthalten keine Komponenten des Simulatoradapters. [Hashes des Reviewlaufs](phase2-zephyr/active-review-artifacts.sha256)

## SPI-/DIO-Kandidat gegen die passive Referenz

Gemessen aus 16 Pristine-Builds. Acht Companion-Profile wurden jeweils mit und ohne Ereignisring gebaut. Referenz ist das passende passive Profil auf `ab8f42d5e9d0664b9ac48f818db0044dc056a501`. Angaben in Byte. Die RAM-Angabe bezeichnet beim Heltec die App-Linkerregion `dram0_0_seg`. Als Flash-Angabe dient die belegte Linkerregion `FLASH`. Die letzte Spalte nennt zusätzlich das Delta der App-Datei `zephyr.bin` beziehungsweise der signierten Heltec-App.

| Profil | Passiv Flash / RAM | Kandidat ohne Ring Flash / RAM | Δ zur Referenz Flash / RAM | Kandidat mit Ring Flash / RAM | Δ durch Ring Flash / RAM | Δ App-Datei ohne Ring / zusätzlich durch Ring |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| ThinkNode M1 MeshCore-only | 505.484 / 228.768 | 507.276 / 228.960 | +1.792 / +192 | 507.452 / 229.600 | +176 / +640 | +1.792 / +176 |
| ThinkNode M1 Dual | 505.532 / 228.768 | 507.324 / 228.960 | +1.792 / +192 | 507.500 / 229.600 | +176 / +640 | +1.792 / +176 |
| T1000-E MeshCore-only | 387.924 / 220.640 | 389.748 / 220.832 | +1.824 / +192 | 389.924 / 221.472 | +176 / +640 | +1.824 / +176 |
| T1000-E Dual | 387.956 / 220.640 | 389.796 / 220.832 | +1.840 / +192 | 389.972 / 221.472 | +176 / +640 | +1.840 / +176 |
| Heltec V3 BLE MeshCore-only | 654.244 / 294.664 | 654.260 / 294.896 | +16 / +232 | 654.260 / 295.544 | +0 / +648 | +16 / +0 |
| Heltec V3 BLE Dual | 654.244 / 294.664 | 654.260 / 294.896 | +16 / +232 | 654.260 / 295.544 | +0 / +648 | +16 / +0 |
| Heltec V3 Wi-Fi MeshCore-only | 879.540 / 335.904 | 879.556 / 336.136 | +16 / +232 | 879.556 / 336.784 | +0 / +648 | +16 / +0 |
| Heltec V3 Wi-Fi Dual | 879.540 / 335.904 | 879.556 / 336.136 | +16 / +232 | 879.556 / 336.784 | +0 / +648 | +16 / +0 |

Bei Heltec kommen in der App-Region `iram0_0_seg` in beiden Varianten je 60 B gegenüber der passiven Referenz hinzu. IROM und DROM sind eigene Adressabbildungen und im Linkerauszug separat aufgeführt. Die MCUboot-Binärdateien sind pro Profil zwischen Ring aus und Ring an bytegleich. Die konfigurierte Libc-Arena beträgt für Heltec BLE 104.212 B ohne und 103.564 B mit Ring. Für Heltec Wi-Fi sind es 62.972 B und 62.324 B. Die dedizierten DIO-Workqueues benötigen keine neuen Stackreservierungen. Alle aufgelösten App-Kconfig-Werte stimmen nach Normalisierung des West-Pfads mit der passiven Referenz überein. Kontakte bleiben bei 350 für M1 und T1000-E sowie 120 für Heltec. [Linker-, ELF-, Kconfig- und TX-Sperrenauszüge](phase2-zephyr/hardware-link-evidence.txt) · [SHA-256 der 32 App-, Bootloader- und UF2-Artefakte](phase2-zephyr/hardware-artifacts.sha256)

Die 16 Ringplätze belegen im ELF 640 B. Die Zähler belegen in beiden Varianten 104 B. Der Unterschied der gesamten RAM-Region umfasst zusätzlich Verwaltungsvariablen und Alignment. Die Werte sind statische Buildmessungen. Heap-Tiefstände, Stack-Hochwasser und Geräte-Latenzen werden im [Geräteprüfplan](phase2-zephyr/HARDWARE_REVIEW.md#geräteabnahme-für-rx-und-cad-only) erhoben.

## Nachprüfung des nativen Kandidaten gegen 83d5002

Die Angaben sind belegte Bytes aus den App-Linkerberichten. Das Delta in Klammern bezieht sich jeweils auf dasselbe Profil mit demselben Ringmodus vom nativen Kandidaten `83d5002`. Auf Heltec enthält RAM die Region `dram0_0_seg`. IRAM ist `iram0_0_seg`.

| Companion | Profil | Ring | Flash (B) | RAM (B) | IRAM (B) |
| --- | --- | --- | ---: | ---: | ---: |
| m1 | meshcore | aus | 508.400 (+1.124) | 229.024 (+64) | – |
| m1 | meshcore | an | 508.576 (+1.124) | 229.664 (+64) | – |
| m1 | dual | aus | 508.432 (+1.108) | 229.024 (+64) | – |
| m1 | dual | an | 508.608 (+1.108) | 229.664 (+64) | – |
| t1000 | meshcore | aus | 390.816 (+1.068) | 220.832 (+0) | – |
| t1000 | meshcore | an | 390.992 (+1.068) | 221.472 (+0) | – |
| t1000 | dual | aus | 390.848 (+1.052) | 220.832 (+0) | – |
| t1000 | dual | an | 391.024 (+1.052) | 221.472 (+0) | – |
| heltec-ble | meshcore | aus | 654.276 (+16) | 294.912 (+16) | 90.672 (+0) |
| heltec-ble | meshcore | an | 654.276 (+16) | 295.560 (+16) | 90.672 (+0) |
| heltec-ble | dual | aus | 654.276 (+16) | 294.912 (+16) | 90.672 (+0) |
| heltec-ble | dual | an | 654.276 (+16) | 295.560 (+16) | 90.672 (+0) |
| heltec-wifi | meshcore | aus | 879.572 (+16) | 336.152 (+16) | 72.080 (+0) |
| heltec-wifi | meshcore | an | 879.572 (+16) | 336.800 (+16) | 72.080 (+0) |
| heltec-wifi | dual | aus | 879.572 (+16) | 336.152 (+16) | 72.080 (+0) |
| heltec-wifi | dual | an | 879.572 (+16) | 336.800 (+16) | 72.080 (+0) |

Die aufgelöste App-Kconfig ist für alle 16 Paare nach Normalisierung der West-Pfade identisch. MCUboot ist in allen acht Heltec-Paaren bytegleich zu `83d5002`. Der Diagnose-FIFO speichert weiterhin 16 Datensätze mit 640 B Nutzspeicher und separatem Verlustzähler. Die Symbolauszüge belegen die native TX-Abweisung in den tatsächlich gelinkten App-Einstiegen. [Linker- und ELF-Auszüge](phase2-zephyr/hardware-review-link-evidence.txt) · [32 Image-Hashes](phase2-zephyr/hardware-review-artifacts.sha256)

## Nachprüfung des LR1110-Kandidaten gegen ec07e21

App-Linkerbelegung in Byte. Die Klammern zeigen das Delta gegen dasselbe Profil mit demselben Ringmodus auf `ec07e217cae7e7e3c507587fbecd362af46d46b5`. Für Heltec steht RAM für `dram0_0_seg` und IRAM für `iram0_0_seg`.

| Ziel | Profil | Ring | Flash (Delta) | RAM (Delta) | IRAM (Delta) |
| --- | --- | --- | ---: | ---: | ---: |
| m1 | meshcore | aus | 508.792 (+392) | 229.024 (+0) | – |
| m1 | meshcore | an | 508.968 (+392) | 229.664 (+0) | – |
| m1 | dual | aus | 508.824 (+392) | 229.024 (+0) | – |
| m1 | dual | an | 509.000 (+392) | 229.664 (+0) | – |
| t1000 | meshcore | aus | 391.280 (+464) | 220.832 (+0) | – |
| t1000 | meshcore | an | 391.456 (+464) | 221.472 (+0) | – |
| t1000 | dual | aus | 391.312 (+464) | 220.832 (+0) | – |
| t1000 | dual | an | 391.488 (+464) | 221.472 (+0) | – |
| heltec-ble | meshcore | aus | 654.276 (+0) | 294.912 (+0) | 90.672 (+0) |
| heltec-ble | meshcore | an | 654.276 (+0) | 295.560 (+0) | 90.672 (+0) |
| heltec-ble | dual | aus | 654.276 (+0) | 294.912 (+0) | 90.672 (+0) |
| heltec-ble | dual | an | 654.276 (+0) | 295.560 (+0) | 90.672 (+0) |
| heltec-wifi | meshcore | aus | 879.572 (+0) | 336.152 (+0) | 72.080 (+0) |
| heltec-wifi | meshcore | an | 879.572 (+0) | 336.800 (+0) | 72.080 (+0) |
| heltec-wifi | dual | aus | 879.572 (+0) | 336.152 (+0) | 72.080 (+0) |
| heltec-wifi | dual | an | 879.572 (+0) | 336.800 (+0) | 72.080 (+0) |

Alle 16 aufgelösten App-Konfigurationen sind nach Normalisierung der West-Pfade identisch. Kontaktlimits und Transportprofile sind damit unverändert. Die acht Heltec-MCUboot-Images sind bytegleich zum Vergleichsstand. Die Linkerberichte zeigen keinen zusätzlichen statischen RAM-Verbrauch. Die ELF-Auszüge dokumentieren die TX-Abweisung in den gelinkten App-Einstiegen und beim T1000-E zusätzlich im LR1110-HAL. Die 32 neuen Image-Hashes wurden nach dem Build geprüft. [Linker-, Kconfig- und ELF-Auszüge](phase2-zephyr/hardware-lr1110-link-evidence.txt) · [SHA-256-Manifest](phase2-zephyr/hardware-lr1110-artifacts.sha256)

## Nachprüfung von 7373fbf

Die Werte stammen aus App-Linkerberichten der gepinnten Companion-Builds. Die Klammern zeigen das Delta gegen `7373fbfc4b5eb3f0a48751c3d44ef339091d9b2e` mit gleichem Board, Profil und Ringmodus. Bei Heltec steht RAM für `dram0_0_seg` und IRAM für `iram0_0_seg`.

| Board | Profil | Ring | Flash in B | RAM in B | IRAM in B |
| --- | --- | --- | ---: | ---: | ---: |
| m1 | meshcore | aus | 508.892 (+100) | 229.024 (+0) | – |
| m1 | meshcore | an | 509.068 (+100) | 229.664 (+0) | – |
| m1 | dual | aus | 508.924 (+100) | 229.024 (+0) | – |
| m1 | dual | an | 509.100 (+100) | 229.664 (+0) | – |
| t1000 | meshcore | aus | 392.180 (+900) | 220.832 (+0) | – |
| t1000 | meshcore | an | 392.356 (+900) | 221.472 (+0) | – |
| t1000 | dual | aus | 392.212 (+900) | 220.832 (+0) | – |
| t1000 | dual | an | 392.388 (+900) | 221.472 (+0) | – |
| heltec-ble | meshcore | aus | 654.276 (+0) | 294.912 (+0) | 90.672 (+0) |
| heltec-ble | meshcore | an | 654.276 (+0) | 295.560 (+0) | 90.672 (+0) |
| heltec-ble | dual | aus | 654.276 (+0) | 294.912 (+0) | 90.672 (+0) |
| heltec-ble | dual | an | 654.276 (+0) | 295.560 (+0) | 90.672 (+0) |
| heltec-wifi | meshcore | aus | 879.572 (+0) | 336.152 (+0) | 72.080 (+0) |
| heltec-wifi | meshcore | an | 879.572 (+0) | 336.800 (+0) | 72.080 (+0) |
| heltec-wifi | dual | aus | 879.572 (+0) | 336.152 (+0) | 72.080 (+0) |
| heltec-wifi | dual | an | 879.572 (+0) | 336.800 (+0) | 72.080 (+0) |

Die aufgelöste App-Kconfig ist nach Normalisierung der Scratch-Pfade in allen 16 Paaren identisch. Damit bleiben auch Transport, Kontaktlimits, Heap-Konfiguration und Stacks gleich. Die beiden nRF-Targets benötigen je Variante 100 B mehr Flash auf dem M1 und 900 B auf dem T1000-E. Statischer RAM und die Heltec-Flash-/IRAM-Regionen bleiben gleich. Die acht Heltec-MCUboot-Images sind bytegleich. Die App-Images haben in allen 16 Paaren unterschiedliche Hashes. Die ELF-Auszüge prüfen die gelinkten regulären und administrativen TX-Einstiege auf `zp_hw_refuse_tx`. Der LR1110-Opcode-Schutz ist bytegleich im Treiberquelltext. Für SX126x sind die komplette HAL-Datei und für beide nRF-Ziele beide SPIM-Treiberdateien bytegleich. Die ELF-Dateien enthalten keine Simulatoradapter-Symbole.

Die 32 gespeicherten Image-Hashes des Ausgangsstands und die 32 Hashes der frisch gebauten Korrektur wurden geprüft. [ELF- und Kconfig-Auszüge](phase2-zephyr/hardware-status-link-evidence.txt) · [SHA-256 der Korrektur](phase2-zephyr/hardware-status-artifacts.sha256)


## Nachprüfung von 2de027f

Die Werte vergleichen den finalen Offline-Build mit den gespeicherten App-Linkerwerten von `2de027f897cf19aca9363708c1443ae0eaf9ea93` bei gleichem Board, Profil und Ringmodus. Bei Heltec stehen RAM und IRAM für `dram0_0_seg` und `iram0_0_seg`.

| Board | Profil | Ring | Flash in B | RAM in B | IRAM in B |
| --- | --- | --- | ---: | ---: | ---: |
| m1 | meshcore | aus | 508.924 (+32) | 229.024 (+0) | – |
| m1 | meshcore | an | 509.100 (+32) | 229.664 (+0) | – |
| m1 | dual | aus | 508.956 (+32) | 229.024 (+0) | – |
| m1 | dual | an | 509.132 (+32) | 229.664 (+0) | – |
| t1000 | meshcore | aus | 392.308 (+128) | 220.832 (+0) | – |
| t1000 | meshcore | an | 392.484 (+128) | 221.472 (+0) | – |
| t1000 | dual | aus | 392.340 (+128) | 220.832 (+0) | – |
| t1000 | dual | an | 392.516 (+128) | 221.472 (+0) | – |
| heltec-ble | meshcore | aus | 654.276 (+0) | 294.920 (+8) | 90.672 (+0) |
| heltec-ble | meshcore | an | 654.276 (+0) | 295.568 (+8) | 90.672 (+0) |
| heltec-ble | dual | aus | 654.276 (+0) | 294.920 (+8) | 90.672 (+0) |
| heltec-ble | dual | an | 654.276 (+0) | 295.568 (+8) | 90.672 (+0) |
| heltec-wifi | meshcore | aus | 879.572 (+0) | 336.160 (+8) | 72.080 (+0) |
| heltec-wifi | meshcore | an | 879.572 (+0) | 336.808 (+8) | 72.080 (+0) |
| heltec-wifi | dual | aus | 879.572 (+0) | 336.160 (+8) | 72.080 (+0) |
| heltec-wifi | dual | an | 879.572 (+0) | 336.808 (+8) | 72.080 (+0) |

Die aufgelösten Transport-, Kontakt-, Heap-, Stack- und Tickwerte wurden gegen die gespeicherten Ausgangswerte geprüft. Die Kontaktlimits betragen 350 für M1 und T1000-E sowie 120 für beide Heltec-Profile. Der M1 benötigt je Variante 32 B mehr Flash, der T1000-E 128 B. Die statischen nRF-RAM-Werte bleiben gleich. Heltec benötigt je Variante 8 B mehr DRAM bei gleichen Flash- und IRAM-Werten. Die acht MCUboot-Binärdateien entsprechen den gespeicherten Basishashes. Laufzeit-Heap, Stack-Hochwasserstände und die Empfangspause zwischen zwei LR1110-Paketen stehen zur Geräteprüfung aus.

Der ELF-Abgleich erfasst `lora_radio_send` und `lora_radio_zc_send_async` in 16 Varianten sowie `lora_radio_test_cw` auf den zwölf SX1262-Varianten. Die LR1110-HAL-Opcode-Sperre entspricht der Ausgangsrevision und wurde im ELF sowie über synthetische SPI-Aufrufe geprüft. Dabei werden SetTx, AutoTxRx, Testträger, unendliche Präambel, BLE-Beacon-Senden und ein gekoppelter CAD-Exit vor dem SPI-Zugriff abgewiesen. Die Firmware enthält keine gelinkten Simulatoradapter.

Die 32 neuen Image-Hashes wurden im isolierten West-Baum mit `sha256sum -c` geprüft. Der Baseline-Vergleich verwendet die versionierten Linkerberichte und Hashes. [Linker-, Kconfig- und ELF-Auszüge](phase2-zephyr/hardware-p1p2-link-evidence.txt) · [SHA-256 der Korrektur](phase2-zephyr/hardware-p1p2-artifacts.sha256)
