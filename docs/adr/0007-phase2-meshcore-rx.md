# ADR-0007 – MeshCore-RX-Erkennung und Dispatcher-Übergabe

**7. Dezember 2026. Unabhängig nachgeprüft und freigegeben mit `phase2-passive-reviewed` auf `ab8f42d`.** Präzisiert den RX-Teil von [ADR 0006](0006-phase2-offline-kandidaten.md).

Die unabhängige Review zu `f71cfa0` reproduzierte den Verlust von `2e 00 a0 01`. Der Dispatcher des Pins `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4` akzeptiert das Wirelayout und der Mesh-Kern ruft den generischen CONTROL-Handler auf. Der bisherige Klassifikator lieferte `UNKNOWN_MESH_TYPE`, weil er die obersten Payload-Bits als Discovery-Typliste auswertete. Die RX-Übergabe hatte eine zweite Abweichung. Sie konnte nach dem Klassifizieren eine verkürzte Kopie an den Dispatcher geben.

| Pfad im ZInkCore-Pin | Verantwortlichkeit |
| --- | --- |
| `src/Dispatcher.cpp:242–324` | Version, Transportcodes, Pfad, Puffergrenzen, Metadaten, Logging und Übergabe an den Mesh-Kern. Die generische Parserakzeptanz umfasst auch strukturell unzulässige oder reservierte Typen. |
| `src/Mesh.cpp:105–137` | Direct und Transport-Direct mit High-Bit und null Hops erreichen den CONTROL-Callback. High-Bit mit verbleibenden Hops endet im Stack. Bei gelöschtem High-Bit bleibt der generische Direct-Routingpfad relevant. Flood und Transport-Flood durchlaufen die vorhandene Flood-Behandlung. |
| `app/CompanionMesh.cpp:1523–1575,3415–3433` | Generische CONTROL-Pushs für High-Bit-Daten bis zur Hostpuffergrenze. Die Discovery-UI hat einen eigenen Zweig für vollständige Repeater-Responses. Der Sendebefehl kennt generische High-Bit-Daten. RAW_CUSTOM hat einen eigenen opaken Push. |
| `app/RepeaterMesh.cpp:1044–1101` | Discovery-Request ab 6 B, optionales Since-Feld ab 10 B. Ausgesandte Responses mit 14 oder 38 B. Neighbour-Verarbeitung ab 38 B mit passendem Knotentyp, Tag und Zeitfenster. Weitere CONTROL-Payloads unterliegen den vorhandenen Stackregeln. |
| `src/Mesh.cpp:149–389,657–703` | RAW_CUSTOM trägt bis zu 184 B opake Daten. Der Stack entscheidet über lokale Direct-Zustellung und Routing. Peer-, Gruppen- und anonyme Daten haben feste sichtbare Hash-, Schlüssel-, MAC- und Ciphertext-Grenzen. Entschlüsselung, Callback und Gültigkeit innerer Nutzdaten verbleiben im Stack. |

Das RX-Profil erkennt CONTROL mit einem vorhandenen Discriminator und behandelt die restlichen Bytes opak. RAW_CUSTOM bleibt einschließlich leerer Payloads darstellbar. Beide Typen verwenden die allgemeinen Routen-, Transport-, Pfad- und Längengrenzen. Der Klassifikator bewahrt die sichtbaren Wire-Regeln der anderen bekannten Typen und weist reservierte Wiretypen ab. AX.25 verlangt weiterhin vollständige Dekodierung. Positive PHY-Evidenz und Ausschluss überlappender Protokollkandidaten gehen der Auswahl voraus.

Die Firmware entnimmt jeden Ringplatz einmal. Bei erfolgreicher MeshCore-Auswahl muss der gesamte Frame in den Zielpuffer passen. Die Bytes gehen über `recvRaw` mit der originalen Länge, RSSI und SNR an den bestehenden Dispatcher. Beide Profile verwenden diesen Pfad. Dual zählt AX.25 weiterhin lokal. [Korpus und Replay](../TEST_STRATEGY.md#nachprüfung-der-meshcore-rx-kompatibilität)
