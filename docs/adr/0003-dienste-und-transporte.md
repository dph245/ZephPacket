# ADR-0003 – Dienste, Transporte und Linklayer-Besitz

**Entschieden am 7. Dezember 2026.**

Companion, KISS, WA8DED, Administration und Monitoring sind logische Dienste. BLE, TCP und USB/Serial sind Adapter mit eindeutiger Dienstauswahl. Bestehende MeshCore-App-Verträge werden erhalten. Die konkrete Verfügbarkeit wird je Board und Build qualifiziert.

Pro AX.25-Funkport arbeitet genau ein L2-Eigentümer. KISS überlässt ihn dem Host, WA8DED ZephPacket. Eine COM-Bridge bleibt optional und außerhalb des L2. BBS und Mailbox laufen auf einem externen Rechner. Details zu BLE-Profil, USB-Portzahl, TCP-Zugriff und Besitzwechsel stehen zur Qualifikation an. [Transporte](../TRANSPORTS.md)

Für Heltec V3 sind separate Dual-Companion-Builds mit BLE und mit Wi-Fi verbindliche Ziele. Beide Protokolldienste laufen im jeweiligen Build gleichzeitig über den gewählten Haupttransport. Der ungenutzte drahtlose Stack wird beim Build ausgeschlossen. BLE plus Wi-Fi bleibt eine optionale Kombination nach vollständiger Protokollintegration und gemessenen RAM-, Flash-, Heap- und Stackreserven. Kontaktlimits, AX.25-Funktionsumfang und betriebliche Reserven bleiben erhalten. [Heltec-Buildmatrix](../RESOURCE_BUDGET.md#heltec-v3-buildmatrix)

Die getrennten Heltec-V3-Referenz-Builds liegen mit identischem Kontaktlimit vor. Das Wi-Fi-Profil hat den UART-Companion des gepinnten ZInkCore-Defaults aktiviert. Das fließt in seinen Linkerwert ein. Der Nachweis der Betriebsreserven und der gleichzeitigen Nutzung beider Dienste gehört zu Phase 3. [Linkervergleich](../RESOURCE_BUDGET.md#heltec-v3-transport-baselines)
