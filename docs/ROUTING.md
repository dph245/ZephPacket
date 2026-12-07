# Digipeating und intelligentes Routing

## Vier Funktionsstufen

| Stufe | Aufgabe | Wirkung auf gewöhnliche AX.25-Endgeräte |
| --- | --- | --- |
| Transparentes UI-Digipeating | Ersten unverbrauchten und explizit passenden Via-Eintrag suchen, H-Bit setzen, FCS neu bilden. Destination, Quelle, Daten und sonstigen Pfad erhalten. Begrenzter UI-Dublettencache und Pfad-/Aliasregeln. | Regulärer expliziter Via-Pfad reicht aus. |
| Connected-Mode-Digipeating | Entsprechende Weiterleitung für I/S/U auf explizitem Via-Pfad. TNC bleibt Digi ohne eigenes Endpunkt-L2 für diese Sitzung. Legitimen Retries und Poll/Final Platz lassen. Keine UI-Dublettensperre auf Connected-Frames anwenden. | Regulärer End-to-End-Link mit festem Via-Pfad. Peer-Timer und Retry-Last bleiben relevant. |
| Intelligente Pfadauswahl | ZephPacket wählt vor Sitzungsaufbau oder pro neuer UI-Übermittlung einen zulässigen Via-Pfad auf Basis gemessener Kanten. Eigene Routing-Nachrichten erst nach Spezifikation. | Bei WA8DED kann ZephPacket einen Pfad beim Aufbau auswählen, der entfernte Peer nutzt reguläres AX.25. Ein KISS-Host kann einen vorgeschlagenen Pfad selbst eintragen. |
| NET/ROM-Interop | Separates späteres Profil mit eigener Semantik für NODES und ggf. Netzwerk-/Transportschicht. | Gegen tatsächliche NET/ROM-Peers prüfen. Alternativ externe Rolle in LinBPQ. Die Fähigkeit, NODES zu lesen, belegt kein interoperables NET/ROM-Routing. |

Ein gewöhnliches Endgerät ohne Anpassung kann einen bereits eingetragenen Via-Pfad verwenden. Ein gewöhnlicher KISS-Host bleibt L2-Eigentümer. Für dynamische Auswahl ist seine Zusammenarbeit bei der Pfadwahl erforderlich, sofern ZephPacket nicht selbst der WA8DED-Endpunkt ist. Ein transparenter Digi darf den vom Host gewählten Pfad eines laufenden Links nicht unbemerkt umschreiben. Bei Pfadausfall im Connected Mode ist ein neuer Verbindungsaufbau mit alternativem Pfad die erste Variante. Ein transparentes dynamisches Zwischenknoten-Netz würde eine separate Routing- oder Gateway-Semantik mit eigenständiger Abnahme erfordern und ist offen.

FlexNet dient als Inspiration für Nachbarbeziehungen, RTT und Pfadwahl. ZephPacket untersucht eine eigene Metrik und setzt keine FlexNet-Protokollkompatibilität voraus. [FlexNet-Nachbarn](https://torborg.com/ka2dew/packet/flexnet/manual/links.htm) · [FlexNet-Zielpfade](https://torborg.com/ka2dew/packet/flexnet/manual/destinations.htm)

## Messdaten und Routingmetrik

Für gerichtete Kanten getrennt erfassen: Sender-/Empfangsrichtung, Daten- und Antwort-Airtime, Nutzlänge, Retry-/ACK-Zuordnung, Stichprobenzahl, Alter, Funkprofil und beobachtete Queue-Latenzen. ACKs aus reiner Passivbeobachtung sind nur bei ausreichend beobachteten beiden Richtungen zuordenbar. Fehlende Beobachtung bleibt unbekannt. RSSI/SNR stammen aus erfolgreich empfangenen Paketen und ergänzen die Messung. Sie ersetzen weder Erfolgswahrscheinlichkeit noch RTT. RTT in Queue-/Backoff-Anteil und beobachtbare Funk-/Antwortanteile aufteilen, sofern die Zeitbasis das trägt. Knotenauslastung und Restbudget werden als Zulässigkeits- oder Latenzkriterien geführt. Wartesekunden sind keine Airtime.

Bevorzugte Pfadmetrik über ein vergleichbares Zeit-/Lastfenster:

> Erwartete Sendezeit aller beteiligten Aussendungen je erwartetes erfolgreich zugestelltes Nutzdatenbyte.

Für die erste Simulation je Kandidat `E[C] / E[B]` schätzen. `C` umfasst tatsächliche Daten-, Digi-, Kontroll- und Retry-Airtime einschließlich verbrauchter Airtime für erfolglose Versuche. `B` zählt jedes am Ziel erfolgreich zugestellte Nutzdatenbyte einmal. ACK-Rückweg, Fenstergröße, Framegrößen, End-to-End-Retries, Eintrittswahrscheinlichkeit jedes Hops und endliche Retry-Limits einbeziehen. Zusätzlich Routing-Overhead pro Nutzdatenbyte berichten und einen definierten Anteil der Steuerlast dem Kostenvergleich zurechnen. Pfade mit `E[B]=0` oder zu schwacher Evidenz erhalten keine sichere Bewertung. Eine lokale Kanten-ETX-Näherung darf für Kandidatenbildung dienen. Das Pfadranking muss im Modell prüfen, ob korrelierte Verluste und verbrauchte Airtime vor einem später verlorenen Hop die Wahl ändern.

## Erkennung, Auswahl und Betrieb

1. **Passiv beginnen.** Lokale RX-Beobachtung und eigenes Linkfeedback in begrenzter gerichteter Nachbartabelle halten. Pro Profil altern lassen und Konfidenz mit Stichproben zählen. Explizite konfigurierbare Pfade sind der Rückfall, auch wenn keinerlei Beobachtungen vorliegen.
2. **Aktive Messung nach Bedarf.** Nur für einen benötigten unbekannten oder veralteten Kandidaten und nur bei freigegebenem Budget. Per Peer und global drosseln. IDs und Timeout für eindeutige Zuordnung. Kein dauerhafter Beacon- oder Probe-Strom unter Last.
3. **Pfad wählen.** Nur einfache Pfade ohne Wiederholung von Knotencalls wählen. Zulässige Via-Anzahl, Rückweg und Framegröße prüfen. Ablauf, Hysterese, Haltezeit und Mindeststichprobe verhindern häufigen Pfadwechsel. Konfiguriertes Failover oder neuer Aufbau bei Ausfall.
4. **Steuerdaten begrenzen.** Entwurf mit begrenzten Tabellen, Sequenz-/Epoch-ID, Ablauf, Hop-Grenze, Deduplikation, kleinen Deltas und zusammengefassten ereignisgesteuerten Updates. Fremde Routingangebote können Auswahl verschlechtern. Identitäts-, Akzeptanz- und Vertrauensmodell vor aktivem Interop-Piloten festlegen. Jede Steuer-/Testaussendung belastet den Radio Manager wie Nutzverkehr.
5. **Vergleichen.** Reproduzierbare Simulation gegen statischen und Hopcount-Pfad mit identischer Last, Kapazität und Fehlermodell. Topologien mit asymmetrischen Links, Ausfall, fehlerhaften/veralteten Meldungen und Überlast. Danach kabelgebundene oder abgeschirmte Messung und erst mit HF-Freigabe ein Pilot. Unbekannte Links explizit ausweisen.

Die Obergrenze für Steuer-Airtime und ein mögliches Wireformat sind offene Entscheidungen. Als Prüfziel für den ersten Entwurf höchstens 5 % der im Szenario zugewiesenen ZephPacket-Airtime für Routing/aktive Messung ansetzen. Zusätzlich bleibt das regulatorische Gesamtlimit verbindlich. Im Offline-Vergleich darf bei identischer Last die Referenzzustellquote nicht sinken. Das Ziel ist geringere Airtime pro zugestelltem Byte auf mindestens einer vorab festgelegten asymmetrischen Topologie. Mess- und Referenzfälle gemeinsam veröffentlichen. [Roadmap Phase 6](../ROADMAP.md#phase-6--intelligentes-routing)

## Langfristige Forschungsoption – Hop-by-Hop mit lokalen AX.25-Links

FlexNet-inspiriert lässt sich ein weiteres Modell untersuchen, bei dem intelligente ZephPacket-Knoten **je Nachbar einen lokalen Connected-Mode-Link** unterhalten. Jeder Hop bestätigt auf seinem eigenen Link. Ein fehlgeschlagener Versuch am dritten Hop könnte dann auf diesem Hop wiederholt werden. Transparente End-to-End-Digis würden denselben Nutzdatenblock bei einem End-to-End-Retry erneut über die bereits durchlaufenen Hops transportieren. Das ist eine Hypothese über das Einsparpotenzial bei Verlusten und kein bereits nachgewiesener Vorteil.

Der Versuch braucht eine eigene Weiterleitungssemantik zwischen intelligenten Knoten. Ein lokales AX.25-ACK belegt zunächst die Übernahme durch den Nachbar. Für Zustellung zum Endgerät wären separate Ende-zu-Ende-Statusregeln, begrenzte Zwischenpuffer, Ablauf und Fehlerweitergabe erforderlich. Zu untersuchen sind auch Backpressure, doppelte Zustellung nach lokaler Wiederverbindung, Schleifen, Ausfall nach ACK und ob zuverlässige Zwischenübernahme persistent sein müsste. Native MeshCore-Weiterleitung und klassische AX.25-Endgeräte behalten ihre bestehenden Wireverträge. Ein möglicher Ein- und Austritt über Edge-Knoten wäre separat zu spezifizieren.

Für die spätere Untersuchung transparentes End-to-End-Digipeating und Hop-by-Hop bei identischen LoRa-Profilen, Weglängen, Nutzdaten und Airtime-Grenzen simulieren. Verlust auf unterschiedlichen Hops und ACK-Rückwegen einspeisen. Erfolgreich zugestellte Bytes, Airtime der Retransmissions, zusätzliche lokale SABM/UA/RR/DISC-Steuerlast, Queue-Hochwasser und Latenz gemeinsam ausweisen. Besonders bei kurzen Transfers und dauerhaft guten Links kann die Quittungs- und Verbindungsmehrlast mögliche Einsparungen aufzehren. Alle lokalen und globalen Kontrollframes würden dem gemeinsamen Radio Manager unterliegen. Die Option ist unverbindlich und **keine Voraussetzung für die erste Repeater-Freigabe**. Ein eigener ADR und ein Auftrag wären Voraussetzung für einen Prototyp.
