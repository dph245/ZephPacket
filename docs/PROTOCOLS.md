# Protokolle und Interoperabilität

## AX.25 und das ZephPacket-LoRa-Profil

Referenz für den AX.25-Kern ist TAPR AX.25 v2.2, Revision Juli 1998. Abschnitte 3.2–3.12 legen Frame und Adressierung fest. Abschnitt 4 und die Zustandsbeschreibung in Anhang C bilden die Grundlage für L2. Die erste Ausbaustufe ist eine dokumentierte Teilmenge mit Modulo 8. Das Mapping auf LoRa ist ein eigenes Kompatibilitätsprofil mit externen Gegenproben. [TAPR AX.25 v2.2](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf) · [Herkunftsmatrix](LICENSING.md#spezifikations--und-herkunftsmatrix)

| Ebene | Geplanter Bytevertrag |
| --- | --- |
| LoRa | Ein empfangener LoRa-Payload entspricht einem AX.25-Frame aus Adressen, Control, typabhängigem PID/Info und zwei FCS-Bytes. LoRa-PHY-CRC bleibt separat. HDLC-Flags, Bitstuffing, AFSK und APRS-Textkapselung sind kein Bestandteil dieses Profils. |
| AX.25-Adresse | Ziel und Quelle sind verpflichtend, Via-Felder folgen. Jedes Feld umfasst sechs um ein Bit verschobene ASCII-Zeichen und ein SSID-Oktett. Großbuchstaben und Ziffern, ggf. nachgestelltes Padding. Endbit genau im letzten Adressfeld. SSID 0–15. Das obere Bit enthält C bzw. H nach Position. 1A verlangt beide reservierten Bits gesetzt und erhält die C-/H-Bits bytegetreu. Gleiche C-Bits sind im Codec als Legacy-Fall darstellbar. Die Interpretation übernimmt später der Linklayer. |
| Control und PID | UI, I, S und definierte U-Typen erhalten typabhängige Längenprüfung. P/F und Sequenzen getrennt dekodieren. PID für I und UI. Auf `0xff` folgt genau ein PID-Erweiterungsoctett. Beide Bytes bleiben erhalten. TEST erlaubt optionale Info ohne PID. Phase 1A akzeptiert RR/RNR/REJ sowie UI/SABM/DISC/DM/UA/TEST. SREJ, SABME, XID, FRMR und andere Controls meldet der Codec als nicht unterstützt. |
| FCS | CRC-16/IBM-SDLC mit reflektiertem Polynom `0x8408`, Init und finalem XOR `0xFFFF`. Im LoRa-Profil niederwertiges Byte zuerst. Unabhängiger CRC-Anker `123456789 → 0x906E`, daneben komplette AX.25-Framevektoren mit plausibler FCS. |
| Grenzen | Höchstens 255 B LoRa-Payload, einschließlich FCS. Für I/UI mit einbyteigem Control und PID bleiben `237 - 7 × Anzahl Via` B AX.25-Info. Ein PID-Escape oder ein kleineres Funkprofil reduziert die Grenze weiter. Profilstart mit bis zu sechs Via-Feldern als AXLoRaTNC-Kompatibilitätsziel. Drei bis sechs Via-Felder sind eine ausdrückliche Erweiterung des ZephPacket-LoRa-Profils gegenüber der TAPR-v2.2-Grenze von zwei Repeatern. Frame- und Rufzeichengrenzen gelten beim Einlesen und beim Schreiben. |
| KISS | Datenframes führen AX.25-Oktette ohne FCS. Der Codec-/Funkrand fügt FCS nach strikter TX-Validierung an bzw. entfernt sie nach erfolgreicher RX-Validierung. 15 B können ein gültiges minimales S-/U-KISS-Datenfeld enthalten, 17 B das entsprechende Funkframe. |

## Codec-API in 1A

Die [C99-API](../include/zephpacket/ax25.h) dekodiert und kodiert vollständige Frames mit FCS. Der Aufrufer stellt ein Zielobjekt oder einen Ausgabepuffer. Ein erfolgreicher Decode referenziert die Info-Bytes im originalen Eingabepuffer. Adress- und Control-Metadaten gehören zum Ausgabeobjekt. Der Aufrufer hält den Eingabepuffer so lange gültig, wie er auf die Info-Bytes zugreift. Der Encoder unterstützt überlappende Info-Bytes auch beim erneuten Kodieren im selben Puffer. Bei Fehler bleibt das jeweilige Ziel unverändert.

Der Codec prüft FCS, Adressform, Endbits, Länge, Control und PID-Präsenz. Calls, SSIDs, C/H, P/F, Sequenzen und die Info-Bytes bleiben zugänglich. Die Entscheidung über Zielrufzeichen, H-Bit-Folge eines tatsächlich weitergeleiteten Frames, Kommandorichtung und Linkzustand gehört ins Protokollmodul. Das LoRa/Datenadapter-Modul stellt später die korrekte PHY-Grenze und das KISS-Framing her. 1A implementiert keinen KISS-Frameparser und kein L2.

## Koexistenz und Klassifikation

Das erste reguläre AX.25-Zielzeichen kodiert Ziffern nach `0x60…0x72` und Großbuchstaben nach `0x82…0xB4`. Die geprüften MeshCore-Dispatcher akzeptieren in den oberen zwei Bits des ersten Bytes nur `00`. Dieses Präfix ist ein Kandidatenfilter. Im AX.25-Zweig müssen Adressen, Endbits, Typgrenzen, Länge und FCS stimmen. Im MeshCore-Zweig gelten der vorhandene MeshCore-Parser und typgerechte strukturelle Grenzen. Anwendungs-Authentifizierung und das eigentliche Routing bleiben beim MeshCore-Stack. Ein ungültiger Kandidat wird keinem anderen Stack ersatzweise zugestellt. Bei künftiger Überschneidung führt eine Mehrdeutigkeit ausschließlich zu Diagnose. [Framebefund und Reichweite](../Evaluierung/quellen-und-frames.md#klassifikation-und-rückwirkung-auf-altgeräte)

Keine MeshCore-Kapselung für AX.25. Legacy-MeshCore erhält auf einem passenden PHY reguläre MeshCore-Frames wie bisher. Die AXLoRaTNC-Gegenrichtung verlangt separate Negativtests, auch mit aktivem KISS-Host, Digi und APRS-Auto-ACK. Ein bestandener kontrollierter Test gilt für die getesteten Geräte und Betriebsarten. Hostmode- oder Altgeräte-Fixes in anderen Projekten sind kein Teil von ZephPacket.

## Passive Klassifikation in 1B

Die Funktion `zephpacket_classify(data, length, phy_crc_ok)` verarbeitet einen vollständigen LoRa-Payload bis 255 B. Sie verlangt eine ausdrücklich positive PHY-Integritätsinformation. Der Rückgabewert besteht aus Protokollselektor und Grund. Bei einem AX.25-Kandidaten gibt sie zusätzlich den exakten Codecfehler aus. Die Kandidatenmasken werden vor der Validierung ausgewertet. Treffen künftig beide zu, wird der Frame bereits an dieser Grenze verworfen. Die festgeschriebenen Präfixe überlappen sich bei keinem der 256 Bytes. AX.25 wird nur nach vollständig erfolgreichem Decode ausgewählt.

Für MeshCore gelten Protokollversion 1 (Versionsbits `00`), optional vier Bytes Transportcodes je Routentyp, Hashmodi mit 1, 2 oder 3 Bytes pro Hop, maximal 64 Pfadbytes und 184 Payloadbytes. Transportcodes und Pfaddaten werden bytegetreu belassen. Die sichtbaren Typgrenzen folgen dem ZInkCore-Pin `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`. Der bestehende Parser und die nachgelagerten Regeln sind für die spätere Firmware-Anbindung maßgeblich.

| Typ | Sichtbare Struktur im RX-Profil v1b.2 |
| --- | --- |
| REQ, RESPONSE, TXT_MSG, PATH | Zwei Adresshashes, zwei MAC-Bytes sowie mindestens ein vollständiger 16-B-Ciphertextblock. Der verschlüsselte innere Pfad bleibt Sache des Stacks. |
| GRP_TXT, GRP_DATA | Kanalhash, zwei MAC-Bytes und ein oder mehrere vollständige Ciphertextblöcke. |
| ANON_REQ | Zielhash, 32-B-Public-Key, zwei MAC-Bytes und ein oder mehrere vollständige Ciphertextblöcke. |
| ACK, ADVERT | Mindestens 4 B ACK-Hash bzw. 100 B für Schlüssel, Zeitstempel und Signatur. Nachfolgende Bytes bleiben unter der allgemeinen Payloadgrenze. |
| TRACE | Direct oder Transport-Direct. Das Pfadbyte zählt bereits gesammelte SNR-Bytes (0–63). Der Payload enthält einen 9-B-Kopf plus vollständige Zieleinträge nach Flag-Bits 0–1 (1, 2, 4 oder 8 B). Bereits gesammelte SNR-Einträge dürfen die Anzahl Zieleinträge nicht überschreiten. |
| MULTIPART | Unterstützt den eingebetteten ACK-Typ ab 5 B. |
| CONTROL | Nichtleerer opaker Payload unter dem bekannten Typ CONTROL. Das erste Payloadbyte ist der Discriminator. Der MeshCore-Stack entscheidet anhand von High-Bit, Route und Hop-Anzahl über die weitere Behandlung. Die Anwendung interpretiert Discovery und generische Steuerdaten. |
| RAW_CUSTOM | Opaker Payload, auch leer. Die Routensemantik und der RAW-Callback gehören dem MeshCore-Stack. |
| Reservierte Typen | 0xC bis 0xE werden verworfen. |

Ein AX.25-FCS-Treffer allein bestimmt kein Protokoll. Ein MeshCore-Frame kann zufällig oder konstruktionsbedingt auf die gleichen letzten beiden Bytes kommen. Ebenso kann eine Mutation bei angeblich intakter PHY-CRC wieder einen syntaktisch zulässigen MeshCore-Frame ergeben. Der Klassifikator bewertet in diesem Fall die empfangenen Bytes. Die Aussage über Abweisung bei PHY-Fehler gilt für die vom RX-Adapter gemeldete Integrität. [Prüfkorpus](../tests/rx/mesh_vectors.py) · [Herkunft](LICENSING.md#herkunft-von-klassifikator-und-prüfkorpus-aus-1b)

## Connected Mode

Modulo-8-L2 unterstützt Aufbau und Abbau einschließlich SABM, UA, DISC und DM, Sequenzen und Sendefenster, RR/RNR/REJ, Poll/Final und Retries. Unerwartete/Fremdziel-Frames dürfen keine fremde Sitzung umschalten. SREJ ist eine spätere Erweiterung. Ebenso bleiben SABME/Modulo 128, zusätzliche Verhandlungsvarianten und Kompatibilitätsmodi optional. Schlanke Profile starten mit MAXFRAME 1 und konfigurierbarem PACLEN. Die effektiv nutzbare Länge berechnet sich aus Funkgrenze und Via-Anzahl. DAMA- und andere historische TNC-Abweichungen werden nur nach dokumentiertem Clientbedarf berücksichtigt.

T1 wird für tatsächlich gesendete, antwortpflichtige Versuche am TX-Endzeitpunkt scharf. Bei mehreren Frames im Sendefenster bleibt die Zuordnung zum ältesten offenen Versuch Teil der L2-Zustandsmaschine. TX-Queue-Deadline und T1 bleiben getrennt. Sicher ohne TX beendete Aufträge verbrauchen keinen On-Air-Retry. Bei unklarem TX-Ausgang erst den Funkzustand klären und einen definierten Linkfehler oder konservativen Recovery-Pfad wählen. Keine sofortige Wiederholung allein aufgrund eines unklaren Treiberstatus. T2 beginnt am Empfang, erlaubt begrenztes ACK-Piggybacking und übergibt fällige ACKs mit eigener Queue-Frist. T3 behandelt Idle-/Keepalive-Zustand. N2 begrenzt Wiederholungen und Link-Recovery. Diese Regeln werden separat für Aufbau, I-Fenster, Poll/Final und Abbau geprüft.

Adaptive T1-Werte aus gültigen RTT-Stichproben bilden eine spätere Kalibrierung innerhalb von Mindest-/Höchstgrenzen. Airtime, Gegenstellen-Backoff, Budget und Peer-Timer berücksichtigen. Keine RTT-Stichprobe verwenden, wenn das zugehörige ACK wegen Retransmission mehrdeutig ist. Dienst bei nicht erfüllbarem Zeitbudget sichtbar ablehnen oder in einen definierten Fehlerzustand bringen. [Airtime-Rechenbeispiele](../Evaluierung/README.md#airtime-und-ax25-timer)

## Host- und Clientprofile

| Schnittstelle | Linklayer und Abnahme |
| --- | --- |
| MeshCore Companion | Bestehende Kommandos, Antworten, Push-Frames und drahtgebundene wie drahtlose Framing-Verträge gegen gepinnte App-/Firmware-Versionen testen. |
| AX.25 KISS | Host besitzt L2. Framing, Escaping, Port und Befehle nach KISS prüfen. Bedeutung von TXDELAY, PERSIST, SlotTime und FullDuplex für einen LoRa-Halbduplexchip dokumentieren. Eine Host-Einstellung kann das Radio-/Duty-Cycle-Gate nicht umgehen. LinBPQ/BPQ32 über USB bzw. TCP testen. LinFBB gegen einen dokumentierten Linux-/KISS- oder BPQ-Anschluss betreiben. |
| WA8DED | ZephPacket besitzt L2. Terminal-/Hostmode-Wechsel, binäre Längen, Kanäle, Status, Polling und Monitorereignisse nach WA8DED und expliziter Client-Matrix implementieren. `JHOST1`, `G`, `I`, `C`, `D` und `M` prüfen. `@B` und andere Erweiterungen anhand realer Client-Traces getrennt belegen. XPacket DOS 1.81b über COM ist der erste Kandidat. |
| Andere AX.25-Anwendungen | Je Client, Version, Transport, Profil und Ergebnis erfassen. KISS-Nutzung beweist keine WA8DED-Kompatibilität. |

[KISS nach Chepponis/Karn](https://ax25.net/kiss.aspx) · [WA8DED Host Mode User’s Guide](https://www.ir3ip.net/iw3fqg/doc/wa8ded.htm) · [LinBPQ/BPQ32 KISS](https://www.cantab.net/users/john.wiseman/Documents/KISS.html) · [XPacket DOS 1.81b](https://sourceforge.net/projects/xpacket/files/xpacket_dos_181b/)
