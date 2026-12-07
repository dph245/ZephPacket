# ADR-0005 – Klassisches Digipeating vor intelligenter Pfadauswahl

**Leitentscheidung vom 7. Dezember 2026. Detailentwurf offen.**

Explizites UI- und Connected-Digipeating gehen vor dynamischem Routing. Der erste intelligente Ansatz wählt einen Pfad vor dem neuen Transfer oder Linkaufbau und bewertet die erwartete Airtime je erfolgreich zugestelltem Nutzdatenbyte. Geeignete Rufzeichen und Via-Pfade bleiben für gewöhnliche AX.25-Peers nutzbar. Änderungen am Pfad eines laufenden Links brauchen einen gesonderten Protokollentwurf.

FlexNet dient als Inspiration. NET/ROM-Interoperabilität bleibt optional. Steuerverkehr ist begrenzt und budgetpflichtig. Metrik, Vertrauen, Pfadwechsel und mögliche Routingframes brauchen Simulation und anschließend eigene technische Entscheidung. [Routing](../ROUTING.md)

Hop-by-Hop mit lokalen AX.25-Verbindungen ist eine spätere Forschungsoption zur Airtime-Wirkung von Retransmissions. Die erste Repeater-Freigabe hängt nicht davon ab. [Forschungsoption](../ROUTING.md#langfristige-forschungsoption--hop-by-hop-mit-lokalen-ax25-links)
