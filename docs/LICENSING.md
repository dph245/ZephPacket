# Lizenzierung, Spezifikationen und Herkunft

Eigenständige ZephPacket-Komponenten sollen unter MIT veröffentlicht werden. Der Lizenztext und SPDX-Kennzeichnungen für neue Dateien werden mit den ersten tatsächlichen Quellbeiträgen festgelegt. Die geplante Produktkennzeichnung ersetzt keine Rechteprüfung für die zusammengebaute Firmware. Für übernommene Komponenten gelten deren eigene Lizenzen und Notices.

| Bestandteil | Herkunft und Behandlung |
| --- | --- |
| Eigenständiger AX.25-Codec, lokales L2, Hostmode, Digi und spätere Routerfunktionen | Neue Implementierung nach den unten dokumentierten Protokollregeln. Sprache und API können dem Zephyr-Projektstil folgen. |
| ZInkCore/ZephCore und vorhandener MeshCore-Kern | Am benannten Commit und pro importierter Datei Lizenz, Urhebervermerke, Patches und Anteile erfassen. Die untersuchten Hauptlizenzen sind MIT. [Lizenz- und Quellenbefunde](../Evaluierung/quellen-und-frames.md#lizenz-und-abhängigkeiten) |
| Zephyr und West-Module | Zephyr-Basis Apache-2.0. Aus dem aufgelösten Manifest alle mitverteilten Module, HALs, Bootloader und Binärblobs gesondert inventarisieren. [Zephyr-Lizenz am Pin](https://github.com/zephyrproject-rtos/zephyr/blob/add26c03d61f469481fefca6256da82a3aff831a/LICENSE) |
| AXLoRaTNC | Gepinnte externe Gegenstation. Der Evaluierungsstand belegt keinen Lizenzgrant für Codeübernahme. Keine Implementierungsdateien, Codeübersetzungen, Test-Fixtures oder generierten Ableitungen übernehmen. |
| OpenWebRX+, dxlAPRS, XPacket, FlexNet, LinBPQ/BPQ32, LinFBB | Externe Beobachtungs-, Dokumentations- oder Interoperabilitätsreferenzen. Eingebundene Softwareartefakte sind in dieser Planung nicht vorgesehen. |

## Spezifikations- und Herkunftsmatrix

Die Matrix ist der Start des Herkunftsnachweises. **Alle geplanten Implementierungen und Vektoren stehen aus.** Bei Arbeitsbeginn je Dokument Abrufdatum, Revision und soweit verfügbar Digest festhalten. Pro geplantem Modul die konkreten Regeln, Abweichungen und Tests angeben. Referenztexte werden verlinkt und in eigenen Worten wiedergegeben.

| Geplantes Modul | Primäre Grundlage | Nachweis bei Implementierung |
| --- | --- | --- |
| AX.25 Adresse, Control, FCS und Codec | TAPR AX.25 v2.2, Juli 1998, §§ 3.2–3.12 und 4.4. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | Dateipfad, genaue Abschnitte, selbst hergeleitete Kodierregeln, unabhängige CRC-/Golden-Vektoren und Negativkorpus. |
| LoRa-Profil und RX-Klassifikation | Lokaler Wirevertrag aus öffentlich dokumentierten Grenzen, eigenen Ableitungen und erlaubten externen Beobachtungen. [Protokollprofil](PROTOCOLS.md) · [Forschungsbefund](../Evaluierung/quellen-und-frames.md#phy-und-on-air-format) | PHY-Profil, Sender-/Empfänger-Version, Transformationsregeln und unabhängige Replays. Quellcodebeobachtungen an AXLoRaTNC begründen Testfälle und werden nicht als Implementierungsvorlage verwendet. |
| L2 Modulo 8 | TAPR AX.25 v2.2, Kapitel 4–6 und Anhang C. ZephPacket-Zeitregeln auf Basis eigener TX-Completion. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | Zustands-/Ereignistabelle, Protokollabweichungen, Fake-Clock-Traces und Gegenprobe je Zustand. |
| KISS | Mike Chepponis und Phil Karn, KISS-TNC-Protokoll, 1987. [KISS-Referenz](https://ax25.net/kiss.aspx) | Framing, Escaping, Parameter und eigene Abbildung auf LoRa als Regeln und Bytevektoren. |
| WA8DED | Williamson/Guelzow, Host Mode User’s Guide, Stand 1993, und dokumentierte Client-Beobachtungen. [WA8DED-Guide](https://www.ir3ip.net/iw3fqg/doc/wa8ded.htm) | Terminal-/Binärmodus, Antwortcodes, Status und gemessene Erweiterungen nach Client und Version. |
| AX.25-Digi | TAPR § 3.12 und explizite Legacy-Digipeater-Tests. [TAPR-Spezifikation](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) | H-Bit, Via-Pfad, UI-Deduplikation, Connected-Retries, getrennte Trace-Evidenz. |
| Intelligentes Routing und NET/ROM | ZephPacket-Metrik. FlexNet-Dokumentation als konzeptionelle Inspiration. Eigenes Wireprofil bzw. Primärreferenz für NET/ROM vor der optionalen Umsetzung festlegen. [Routingkonzept](ROUTING.md) | Eigene Spezifikation, Simulation und reproduzierbare Kantenmessung. Interoperabilitätsaussagen mit namentlicher Referenz und Version. |

## Nachweis pro Datei, Abhängigkeit und Testdaten

Bei der Aufnahme je Eintrag dokumentieren: Pfad/Version, Ursprung als Eigenentwicklung, Übernahme oder Beobachtung, Rechte/SPDX, Spezifikationsrevision und Abschnitte, Kurzbeschreibung eigener Entscheidungen, Herkunft und Freigabe der Tests, verantwortlicher Review und offene Fragen. Für importierte Datei-/Snippetbestandteile den exakten Commit und die mitgelieferten Notices erfassen. Für externe Beobachtungen nur das erforderliche Verhalten, anonymisierte eigene Mitschnitte oder freigegebene Rohdaten verwenden. Golden-Vektoren aus Spezifikation, mathematisch unabhängigem Prüfer oder eigener Gegenstellenmessung erzeugen und ihre Herkunft kennzeichnen. Implementierung und Testgenerator dürfen nicht dieselbe unüberprüfte Funktion für Sollwerte verwenden.

Vor einem Release ein Abhängigkeitsinventar aus dem resolved West-Manifest und tatsächlich eingebundenen Komponenten erstellen. Font-, Crypto-, Boot- und Radio-Firmwareartefakte einzeln behandeln. Lizenzinventar und Notices mit dem konkreten Firmwareartefakt abgleichen. Public-GitHub-Sichtbarkeit ist kein Beleg für die Einbindung in ein anderes Produkt. [GitHub zum Lizenzstatus öffentlicher Repositories](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/licensing-a-repository)
