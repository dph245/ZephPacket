# Lizenzierung, Spezifikationen und Herkunft

Der eigenständige AX.25-Codec, seine nativen Tests und die Builddefinition aus 1A stehen unter [MIT](../LICENSE) und sind mit SPDX gekennzeichnet. Die geplante Produktkennzeichnung ersetzt keine Rechteprüfung für die zusammengebaute Firmware. Für übernommene Komponenten gelten deren eigene Lizenzen und Notices.

| Bestandteil | Herkunft und Behandlung |
| --- | --- |
| Eigenständiger AX.25-Codec, lokales L2, Hostmode, Digi und spätere Routerfunktionen | Neue Implementierung nach den unten dokumentierten Protokollregeln. Sprache und API können dem Zephyr-Projektstil folgen. |
| ZInkCore/ZephCore und vorhandener MeshCore-Kern | Am benannten Commit und pro importierter Datei Lizenz, Urhebervermerke, Patches und Anteile erfassen. Die untersuchten Hauptlizenzen sind MIT. [Lizenz- und Quellenbefunde](../Evaluierung/quellen-und-frames.md#lizenz-und-abhängigkeiten) |
| Zephyr und West-Module | Zephyr-Basis Apache-2.0. Aus dem aufgelösten Manifest alle mitverteilten Module, HALs, Bootloader und Binärblobs gesondert inventarisieren. [Zephyr-Lizenz am Pin](https://github.com/zephyrproject-rtos/zephyr/blob/add26c03d61f469481fefca6256da82a3aff831a/LICENSE) |
| AXLoRaTNC | Gepinnte externe Gegenstation. Der Evaluierungsstand belegt keinen Lizenzgrant für Codeübernahme. Keine Implementierungsdateien, Codeübersetzungen, Test-Fixtures oder generierten Ableitungen übernehmen. |
| OpenWebRX+, dxlAPRS, XPacket, FlexNet, LinBPQ/BPQ32, LinFBB | Externe Beobachtungs-, Dokumentations- oder Interoperabilitätsreferenzen. Eingebundene Softwareartefakte sind in dieser Planung nicht vorgesehen. |

## Spezifikations- und Herkunftsmatrix

Die Matrix ist der Start des Herkunftsnachweises. **Der Codec und die synthetischen Testvektoren aus 1A sind umgesetzt.** Bei weiteren Arbeitspaketen je Dokument Abrufdatum, Revision und soweit verfügbar Digest festhalten. Pro geplantem Modul die konkreten Regeln, Abweichungen und Tests angeben. Referenztexte werden verlinkt und in eigenen Worten wiedergegeben.

| Geplantes Modul | Primäre Grundlage | Nachweis bei Implementierung |
| --- | --- | --- |
| AX.25 Adresse, Control, FCS und Codec | TAPR AX.25 v2.2, Juli 1998, §§ 3.2–3.12 und 4.4. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | Dateipfad, genaue Abschnitte, selbst hergeleitete Kodierregeln, unabhängige CRC-/Golden-Vektoren und Negativkorpus. |
| LoRa-Profil und RX-Klassifikation | Lokaler Wirevertrag aus öffentlich dokumentierten Grenzen, eigenen Ableitungen und erlaubten externen Beobachtungen. [Protokollprofil](PROTOCOLS.md) · [Forschungsbefund](../Evaluierung/quellen-und-frames.md#phy-und-on-air-format) | PHY-Profil, Sender-/Empfänger-Version, Transformationsregeln und unabhängige Replays. Quellcodebeobachtungen an AXLoRaTNC begründen Testfälle und werden nicht als Implementierungsvorlage verwendet. |
| L2 Modulo 8 | TAPR AX.25 v2.2, Kapitel 4–6 und Anhang C. ZephPacket-Zeitregeln auf Basis eigener TX-Completion. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | Zustands-/Ereignistabelle, Protokollabweichungen, Fake-Clock-Traces und Gegenprobe je Zustand. |
| KISS | Mike Chepponis und Phil Karn, KISS-TNC-Protokoll, 1987. [KISS-Referenz](https://ax25.net/kiss.aspx) | Framing, Escaping, Parameter und eigene Abbildung auf LoRa als Regeln und Bytevektoren. |
| WA8DED | Williamson/Guelzow, Host Mode User’s Guide, Stand 1993, und dokumentierte Client-Beobachtungen. [WA8DED-Guide](https://www.ir3ip.net/iw3fqg/doc/wa8ded.htm) | Terminal-/Binärmodus, Antwortcodes, Status und gemessene Erweiterungen nach Client und Version. |
| AX.25-Digi | TAPR § 3.12 und explizite Legacy-Digipeater-Tests. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | H-Bit, Via-Pfad, UI-Deduplikation, Connected-Retries, getrennte Trace-Evidenz. |
| Intelligentes Routing und NET/ROM | ZephPacket-Metrik. FlexNet-Dokumentation als konzeptionelle Inspiration. Eigenes Wireprofil bzw. Primärreferenz für NET/ROM vor der optionalen Umsetzung festlegen. [Routingkonzept](ROUTING.md) | Eigene Spezifikation, Simulation und reproduzierbare Kantenmessung. Interoperabilitätsaussagen mit namentlicher Referenz und Version. |

## Herkunft des Codecs und der Vektoren aus 1A

| Dateien | Herkunft und Umsetzung |
| --- | --- |
| [API](../include/zephpacket/ax25.h), [Codec](../src/ax25/ax25.c) | Eigene C99-Implementierung, MIT. TAPR AX.25 v2.2, Juli 1998, abgerufen am 7. Dezember 2026. §§ 3.2–3.5, 3.7–3.8, 3.12 und 4.2 liefern Adresse, PID, FCS und Control. § 4.3.3.8 liefert TEST mit optionaler Info. Maximal sechs Via-Felder, LoRa-Byteordnung und strikte Behandlung der reservierten SSID-Bits wie im [lokalen Profil](PROTOCOLS.md#ax25-und-das-zephpacket-lora-profil) festgelegt. |
| [Vektorgenerator](../tests/ax25/golden_vectors.py), [Golden-Vektoren](../tests/ax25/golden_vectors.h) | Eigene synthetische Eingaben gemäß denselben Spezifikationsabschnitten. Die unabhängige Referenz spiegelt Bytes, verwendet Python `binascii.crc_hqx` in MSB-Reihenfolge und spiegelt das Ergebnis. Der C-Codec rechnet reflektiert mit `0x8408`. Der bekannte Testwert `0x906e` für `123456789` verankert beide. Keine übernommenen Test-Fixtures oder externen Mitschnitte. |
| [Hosttests](../tests/ax25/test_ax25.c), [CMake](../CMakeLists.txt) | Eigenständige Tests und Builddefinition, MIT. C-Standardbibliothek für Codec und Test-Harness, Python-Standardbibliothek nur für die unabhängige Vektorprüfung. |

## Herkunft von Klassifikator und Prüfkorpus aus 1B

| Dateien | Herkunft und Umsetzung |
| --- | --- |
| [API](../include/zephpacket/classify.h), [Klassifikator](../src/rx/classify.c), [Builddefinition](../CMakeLists.txt) | Eigene C99-Implementierung unter MIT. AX.25-Kandidat aus TAPR AX.25 v2.2 § 3.12 und dem lokalen LoRa-Profil. Der vollständige Decoder bleibt bei den Regeln aus 1A. Die MeshCore-Struktur leitet sich aus dem ZInkCore-Git-Archiv am Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` ab, geprüft am 7. Dezember 2026. Relevante Stellen sind `include/mesh/Packet.h`, `include/mesh/MeshCore.h`, `src/Dispatcher.cpp::tryParsePacket`, `src/Mesh.cpp::onRecvPacket`, `src/Utils.cpp::MACThenDecrypt` und `app/RepeaterMesh.cpp::onControlDataRecv`. Keine Übernahme von ZInkCore-Implementierung oder AXLoRaTNC-Code. [Abgeleitete Wire-Regeln](PROTOCOLS.md#passive-klassifikation-in-1b) |
| [Generator](../tests/rx/mesh_vectors.py), [Korpus v1b.2](../tests/rx/mesh_vectors.h) | MIT. Synthetische Fälle mit literalen Headern, Pfadbytes und Typ-/Längenerwartungen. Der zufällige FCS-Treffer stammt aus einem LCG ab Seed `0x6C6F5261`, Versuch 12.700. Dieser Fall und die gezielten FCS-Treffer verwenden die unabhängige CRC-Referenz aus 1A. Kein Mitschnitt und keine personenbezogenen Daten. |
| [Vektortests](../tests/rx/test_classify.c), [Fuzz-Harness](../tests/rx/fuzz_rx.c), [Hostbenchmark](../tests/rx/bench_classify.c) | Eigene MIT-Prüfwerkzeuge. Sie verwenden das synthetische Korpus und die Golden-Vektoren aus 1A. Fuzzing mit festem Xorshift32 und bytegenauen Rundlaufprüfungen. Benchmark mit POSIX-Monotonuhr. Keine neue Laufzeitabhängigkeit für die Bibliothek. |
| [Heltec-Baseline-Fragmente und Messdaten](baseline/heltec-v3/) | Eigene MIT-Kconfig-Fragmente, die den gepinnten ZInkCore-Build konfigurieren. Die App, Module und Blobs bleiben Teil der externen Baseline. Die im Repository abgelegten Auszüge und Hashes stammen aus Offline-Buildmessungen. |

## Herkunft des Radio Managers aus Phase 2

| Dateien | Herkunft und Umsetzung |
| --- | --- |
| [API](../include/zephpacket/radio.h), [Manager](../src/radio/radio.c), [Builddefinition](../CMakeLists.txt) | Eigenständige C99-Implementierung unter MIT. Grundlage sind [ADR 0002](adr/0002-gemeinsamer-radio-manager.md) sowie die Architekturabschnitte zum Radio- und Airtime-Vertrag. AX.25 v2.2 §§ 4.4.1 und 6 liefern den Kontext für den späteren Antworttimer. Phase 2 implementiert die ZephPacket-Zeitbasis am Sendeschluss. Der Kern liest keine Protokollfelder und bringt keine neuen Laufzeitabhängigkeiten mit. |
| [Fake-Radio und Referenzrechnungen](../tests/radio/test_radio.c) | Eigene MIT-Hosttests. Synthetische Zeit- und Fehlerszenarien, Xorshift32 mit Seed `0x2ad15eed`, exakte Intervallüberlappung und lineare Buchungshistorie als unabhängige Sollrechnung. Die Stoppregressionen rekonstruieren die beiden synthetischen Ablaufbeobachtungen der dritten Review zu `564fc4c` und ergänzen eine eigene Erfassungsmatrix. Der MeshCore-TX-Vergleich verwendet geprüfte synthetische Vektoren aus dem versionierten RX-Korpus. Keine externen Mitschnitte. |

Die Review-Nacharbeit an denselben MIT-Dateien leitet Deadline, IRQ-Erfassung, Kontrollvorrang und Konfigurationswiederherstellung aus dem aktualisierten [ZephPacket-Radiovertrag](ARCHITECTURE.md#hardwareunabhängiger-stand-in-phase-2) ab. Die neuen Prüffälle verwenden synthetische virtuelle Zeiten und denselben Fake-Treiber.

Die zweite Nacharbeit ergänzt in denselben MIT-Dateien die TX-Abschlussmatrix, CAD-Dauergrenzen und die Grenze der IRQ-Weckung. Die Fälle leiten sich aus dem internen Review und dem [Treibervertrag](../include/zephpacket/radio.h) ab. AX.25 v2.2 §§ 4.4.1 und 6 liefern weiterhin den Kontext für T1. Alle zusätzlichen Zeitstempel und Fehler sind synthetisch.

## Nachweis pro Datei, Abhängigkeit und Testdaten

Bei der Aufnahme je Eintrag dokumentieren: Pfad/Version, Ursprung als Eigenentwicklung, Übernahme oder Beobachtung, Rechte/SPDX, Spezifikationsrevision und Abschnitte, Kurzbeschreibung eigener Entscheidungen, Herkunft und Freigabe der Tests, verantwortlicher Review und offene Fragen. Für importierte Datei-/Snippetbestandteile den exakten Commit und die mitgelieferten Notices erfassen. Für externe Beobachtungen nur das erforderliche Verhalten, anonymisierte eigene Mitschnitte oder freigegebene Rohdaten verwenden. Golden-Vektoren aus Spezifikation, mathematisch unabhängigem Prüfer oder eigener Gegenstellenmessung erzeugen und ihre Herkunft kennzeichnen. Implementierung und Testgenerator dürfen nicht dieselbe unüberprüfte Funktion für Sollwerte verwenden.

Vor einem Release ein Abhängigkeitsinventar aus dem resolved West-Manifest und tatsächlich eingebundenen Komponenten erstellen. Font-, Crypto-, Boot- und Radio-Firmwareartefakte einzeln behandeln. Lizenzinventar und Notices mit dem konkreten Firmwareartefakt abgleichen. Public-GitHub-Sichtbarkeit ist kein Beleg für die Einbindung in ein anderes Produkt. [GitHub zum Lizenzstatus öffentlicher Repositories](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/licensing-a-repository)

## Herkunft der isolierten Zephyr-Integration

| Dateien | Herkunft und Behandlung |
| --- | --- |
| [Offline-Grenze, TX-Ereignispfad und Buildskripte](../integration/zephyr/) | Eigenständige MIT-Implementierung für `radio.h` und den 1B-RX-Vertrag. Zephyr-API aus dem Baseline-Pin, Apache-2.0. Verwendet Kernel-Timer, Semaphor und Spinlock. Grundlage des Ereignispfads ist ADR 0002 mit Ergänzung ADR 0006. |
| [ZInkCore-Diff](../integration/zephyr/zinkcore.patch), [Zephyr-Diff](../integration/zephyr/zephyr.patch) | Kontext aus den archivierten ZInkCore- und gepatchten Zephyr-Dateien der dokumentierten 0A-Pins. Bestehende SPDX- und Urhebervermerke bleiben erhalten. CRC-Quellen sind das vorhandene SX1262-Headerregister und LR1110 `GetLoRaRxInfo` gemäß UM.LR1110.W.APP Rev. 2.2 § 7.2.14. Es werden nur Diffs eingecheckt. |
| [Adaptertests](../integration/zephyr/tests/) und [Buildnachweise](phase2-zephyr/) | Eigene MIT-Zephyr-Tests mit synthetischen Kernel-Timer-, IRQ- und Stopp-Ereignissen. RX-Replay aus den bestehenden synthetischen 1A- und 1B-Vektoren. Gemessene statische Linkerwerte und Hashes stammen aus Offline-Builds. |
| [RX-Übergabe](../integration/zephyr/rx_dispatch.c), [Baseline-Replay](../integration/zephyr/baseline-tests/) und [Testskript](../integration/zephyr/test-rx-baseline.sh) | Eigene MIT-Quellen für die in ADR 0007 dokumentierten Grenzen. Replay mit Dispatcher, Mesh-Kern und Host-Fixture aus dem gepinnten ZInkCore-Archiv. Das Review-P2 und die weiteren Bytes sind synthetisch. Die originalen Host- und Firmwarequellen bleiben in ihren jeweiligen Lizenzkontexten im Archiv. |
| Offline-IRQ-Decoder und Test auf `codex/phase2-active-adapters` | MIT. Registermasken aus gepinntem Zephyr `drivers/lora/native/sx126x/sx126x_regs.h` und dem gepinnten Modul LoRa Basics Modem `lr11xx_system_types.h`. Synthetische Statuswörter und keine zusätzliche Firmware-Abhängigkeit. |
| [Gemeinsamer Offline-Adapter und SPI-Layout](../integration/zephyr/active/) | Eigenständige MIT-Quellen auf Basis des Radiovertrags aus ADR 0002/0006/0008. SX1261/2 DS.SX1261-2.W.APP Rev. 2.2 §§ 13.1.2, 13.3, 13.4 und 13.6.1 für Standby, CAD, DIO, IRQ und Modus. LR1110 UM.LR1110.W.APP Rev. 2.2 §§ 2.2, 3.4–3.5, 4.1 und 7.2.3 für Stat1/Stat2, Resetursache, IRQ und Standby/CAD. Gegenprobe an den gepinnten Zephyr- und LoRa-Basics-Modem-Headern bzw. HAL-Einstiegen. Die Implementierung verwendet keine externen Code-Snippets und keine zusätzliche Abhängigkeit. [SX1261/2](https://w2.electrodragon.com/Chip-dat/SemTech-dat/SX1262-dat/DS_SX1261_2%20V2-2.pdf) · [LR1110](https://manualzz.com/doc/89606222/semtech-lr1110-lora%C2%AE-transceiver-user-manual) |
| [SX1262-/LR1110-Simulatorfälle](../integration/zephyr/tests/test_chip_adapter.c) und [CTest-Einbindung](../CMakeLists.txt) | Eigene MIT-Testbytes für unabhängige SPI-Antworten sowie synthetische DIO-Flanken, Timestamps und RF-/Stopp-Befunde. Prüffälle für Zugriff, Besitz, Reset, IRQ-Grenze, physische Endzeit im Modell, CAD und Pretrigger-Negativbeleg. Die eigenen synthetischen P2-Regressionen zu ADR 0008 setzen SPI-Fehler relativ zu Auftrags- und IRQ-Fristen sowie CAD-Flanken relativ zum modellierten Start. Sie verwenden die bestehenden, oben zugeordneten SPI-Formate. Keine Messungen oder HF-Mitschnitte. |

## Native SPI-/DIO-Anbindung der Companion-Kandidaten

| Artefakt | Herkunft, Rechte und Prüfung |
| --- | --- |
| [Zephyr- und ZInkCore-Hardwarepatches](../integration/zephyr/hardware/) | Änderungen am gepinnten Zephyr- und ZInkCore-Treiberkontext. Die ursprünglichen Apache-2.0- und sonstigen Vermerke bleiben erhalten. SPI, IRQ, CAD und Standby stützen sich auf die oben registrierten Abschnitte des SX1261/2-Datenblatts und LR1110-Benutzerhandbuchs. SX1261/2 § 13.5.1 belegt die Statusbyte-Position. LR1110 GetStatus, GetLoRaRxInfo und ReadBuffer8 wurden gegen den gepinnten Semtech-HAL geprüft. |
| [CAD-Executor](../integration/zephyr/hardware/cad.c), [Diagnose](../include/zephpacket/radio_diagnostic.h) und [Ring](../integration/zephyr/hardware/diagnostic.c) | Eigene MIT-Implementierung für Capture, Frist, Fehlerdiagnose und begrenzte Ablage mit vorhandenen Zephyr-Kernel-APIs. ID, Terminalursache und Airtime stammen aus dem Radio-Manager-Vertrag. Keine neue Abhängigkeit. |
| [Test des nativen CAD-Ablaufs](../integration/zephyr/tests/test_hardware_cad.c) und [Manager-Korrelation](../tests/radio/test_radio.c) | Eigene synthetische Zephyr- und CTest-Fixtures für CAD-Flags, Reihenfolge, Diagnoseverluste, Auftragsfristen und Airtime. Keine externen Mitschnitte, Geräte- oder RF-Messungen. |

| Nacharbeit zu `83d5002` | Herkunft und Prüffälle |
| --- | --- |
| [SPIM-Timeoutpatch](../integration/zephyr/hardware/nrfx-spim-timeout.patch) | Eigene Änderung im Apache-2.0-Treiberkontext von Zephyr `add26c03`. Die Nordic-HAL ist auf `ab12c8b987bc0d4f28c14338891c1657490c24cb` gepinnt. Grundlage sind `spi_context`, der SPIM-Abort und die GPIO-CS-Freigabe des Pins. Der gepinnte Idle-/IRQ-Pfad wurde gegen ausbleibenden Callback, ein beim Abort anstehendes END und Abschluss unmittelbar vor Abort geprüft. Der öffentlich indexierte [Zephyr-SPIM-Treiber](https://github.com/zephyrproject-rtos/zephyr/blob/main/drivers/spi/spi_nrfx_spim.c) zeigt dieselbe callbackabhängige Timeout-Struktur. Der Befund ist grundsätzlich upstream-relevant. Andere SPIM-SoCs, DMM-Konfigurationen und Mehrkernbetrieb benötigen eine gesonderte Prüfung für eine Einreichung. |
| [Gemeinsame CAD-Fristprüfung](../integration/zephyr/cad_timing.h), [native Regressionen](../integration/zephyr/tests/pinned/) und [Zephyr-CAD-Tests](../integration/zephyr/tests/test_hardware_cad.c) | Eigene MIT-Quellen auf Basis von ADR 0008/0009 und der oben registrierten Semtech-Abschnitte zu CAD, IRQ, DIO und Standby. Der Hosttest extrahiert die jeweils gebauten Treiberfunktionen aus dem gepinnten West-Baum. GPIO-, SPI-, Timer- und IRQ-Ereignisse sind synthetisch. Geprüft sind RX-Rearm, NSS vor der Busfreigabe, nächster Standby-Befehl, Start- und Dispatch-Grenzen, IRQ-Evidenz und Recovery. |
