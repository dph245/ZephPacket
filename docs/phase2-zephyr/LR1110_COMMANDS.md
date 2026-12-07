# LR1110-Befehlsnachweis für RX, Recovery und CAD

Gültig für den TX-gesperrten T1000-E-Kandidaten. Grundlage sind der gepinnte Semtech-SWDR001-Treiber aus LoRa Basics Modem und UM.LR1110.W.APP Rev. 2.2, insbesondere §§ 2.1.10, 3.1–3.6, 4.1, 7.2 und 19. [Semtech-Produktdokumentation](https://www.semtech.com/products/wireless-rf/lora-edge/lr1110) · [Benutzerhandbuch Rev. 2.2](https://manualzz.com/doc/89606222/semtech-lr1110-lora%C2%AE-transceiver-user-manual)

## Bestätigung je Befehl

Ein bestätigter Schreibbefehl erfordert einen erfolgreichen SPI-Transfer einschließlich NSS-Freigabe, BUSY-Low und einen separaten Null-Read mit `Stat1.CMD_OK` ohne Resetlatch. Der Status muss aus der laufenden Firmware stammen und darf keine reservierten Werte enthalten. Die letzte Spalte nennt zusätzliche Belege und dokumentiert Abweichungen für Reset, Standby, Leseantworten und Duty-Cycle-RX.

| Vorgang | Befehl | Opcode | Bestätigung |
| --- | --- | --- | --- |
| Gerätestart, Watchdog | Hardware-Reset | GPIO | Geprüfte Assert-/Deassert-Rückgaben, Boot-Wartezeit und BUSY-Low. Der Watchdog beendet den alten Auftrag. Explizite Neukonfiguration baut das Gerät wieder auf. |
| Gerätestart und Wiederaufbau | GetVersion | `0x0101` | SPI-Befehlsphase, BUSY-Low und gültige `CMD_DAT`-Antwort. Firmwareversion bestimmt die Verfügbarkeit von DriveDiosInSleepMode. |
| Recovery, RX- und CAD-Übergänge | SetStandby RC | `0x011c` | Transport und BUSY-Low, Null-Read mit `CMD_OK`, Flash-Firmware und Standby-RC-Modus. Bei Recovery darf hierfür der Resetlatch gesetzt sein. |
| Resetquittierung | GetStatus | `0x0100` | Den rohen Latch zuerst per Null-Read erfassen. Expliziter GetStatus mit vollen sechs Bytes. Nach SPI und BUSY bestätigt ein Null-Read `CMD_OK`, Standby RC und den gelöschten Latch. |
| Recovery und Kalibrierung | GetErrors | `0x010d` | `CMD_DAT`-Antwort. Der Fehlerwert nach Board- und Image-Kalibrierung muss null sein. |
| Vor Board-Kalibrierung | ClearErrors | `0x010e` | Bestätigter Schreibbefehl. Vorherigen Fehlerwert im Init-Pfad lesen und bei Bedarf protokollieren. |
| Boardaufbau | SetTcxoMode | `0x0117` | Bestätigter Schreibbefehl bei TCXO-Konfiguration laut Devicetree. |
| Boardaufbau | SetRegMode | `0x0110` | Bestätigter Schreibbefehl für DC/DC. |
| Boardaufbau | SetDioAsRfSwitch | `0x0112` | Bestätigter Schreibbefehl für die Devicetree-RF-Switch-Konfiguration. |
| Boardaufbau | DriveDiosInSleepMode | `0x012a` | Bestätigter Schreibbefehl bei unterstützter Firmware. Bei älterer LR1110-Firmware gilt die dokumentierte Board-Pull-down-Voraussetzung. |
| Boardaufbau | Calibrate | `0x010f` | Bestätigter Schreibbefehl, anschließend Fehlerregister auswerten. |
| Boardaufbau | SetRxTxFallbackMode | `0x0213` | Bestätigter Schreibbefehl für Standby RC. |
| Boardaufbau | SetPacketType | `0x020e` | Bestätigter Schreibbefehl für LoRa. |
| Frequenzabhängige Konfiguration | CalibImage | `0x0111` | Bestätigter Schreibbefehl und gültiges GetErrors ohne gesetzte Fehler. |
| Modemprofil | SetRfFrequency | `0x020b` | Bestätigter Schreibbefehl. |
| Modemprofil | SetModulationParams | `0x020f` | Bestätigter Schreibbefehl. |
| Modemprofil | SetPacketParams | `0x0210` | Bestätigter Schreibbefehl. |
| Modemprofil | SetLoRaSyncWord | `0x022b` | Bestätigter Schreibbefehl. |
| RX-Verstärkung | SetRxBoosted | `0x0227` | Bestätigter Schreibbefehl nach vollständigem Modemprofil. |
| RX/CAD | SetDioIrqParams | `0x0113` | Bestätigter Schreibbefehl. GPIO-Maskierung, Low-Prüfung und Armierung sind eigene Host-GPIO-Nachweise. |
| RX/CAD | ClearIrq | `0x0114` | Bestätigter Schreibbefehl, im aktiven IRQ-Pfad mit selektiver Maske und erneuter Statuslesung. Vollständiges Löschen bei der nativen Fence erfordert bestätigten Standby. |
| Reguläres RX, Folge-RX, temporäres RSSI-RX | SetRx | `0x0209` | Bestätigter Schreibbefehl nach DIO-Armierung. Reguläres RX ohne Host-Timeout nutzt einen Paketempfang ohne Chip-Timeout. Endliche Timeouts bleiben unter dem kontinuierlichen Sonderwert. |
| Duty-Cycle-RX | SetRxDutyCycle | `0x0214` | SPI- und BUSY-Abschluss nach bestätigter Konfiguration und DIO-Armierung. Ein zusätzlicher NSS-Zugriff kann den Zyklus beenden, daher gibt es hier keinen unmittelbaren Post-Command-Read. Die explizite RTC-Taktquellenkonfiguration ist offen. Der tatsächliche Start ist Teil der gesonderten [Duty-Cycle-Geräteabnahme](HARDWARE_REVIEW.md#zurückgestellt-lr1110-duty-cycle-rx-auf-t1000-e). |
| CAD-only | SetCadParams | `0x020d` | Bestätigter Schreibbefehl mit gesperrtem CAD-Exit außer Standby RC. |
| CAD-only | SetCad | `0x0218` | Bestätigter Schreibbefehl als konservative Startobergrenze und separater gültiger, zeitlich plausibler `CAD_DONE`-Befund für das aktuelle Token. |
| RX-/CAD-Evidenz | Null-Read | sechs Nullbytes | BUSY-Low und SPI-Erfolg. `CMD_OK`, gültiger Stat2 ohne Resetlatch und bekanntes IRQ-Bitfeld. |
| Frameübergabe | GetLoRaRxInfo, GetRxBufferStatus, GetPacketStatus, ReadBuffer8 | `0x0230`, `0x0203`, `0x0204`, `0x010a` | Geprüfte `CMD_DAT`-Antworten, CRC-Nachweis und gültige Puffergrenzen. |
| RX-Puffer nach Abschluss | ClearRxBuffer | `0x010b` | Bestätigter Schreibbefehl vor erneuter Verwendung des Puffers. |
| Optionale Rekalibrierung | SetSleep, danach SetStandby | `0x011b`, `0x011c` | SPI und Schlafwartezeit, dann bestätigtes SetStandby vor neuen Kalibrierbefehlen. Schlaf ist kein Nachweis der Freigabe. |

Jeder fehlgeschlagene Wiederaufbau lässt RX/CAD gesperrt. Die nächste explizite Konfiguration wiederholt den gesamten Board- und Modemaufbau auch nach erfolgreich quittiertem Reset. Die Freigabe folgt erst nach geprüftem Chip-Standby, IRQ-Fence und DIO-Low. Die Empfangsflanke wird beim Start der neuen Operation installiert.

## IRQ-Lesung und Clear-Maske

§ 3.4.1 definiert einen Null-Read ohne Resetquittierung. `CMD_DAT` liefert Antwortdaten an der Stelle des IRQ-Worts. § 4.1.2 definiert eine 32-Bit-Write-one-to-clear-Maske. Die Zuordnung entspricht der für die IRQ-Routingmaske. Das Handbuch beschreibt weder einen atomaren IRQ-Schnappschuss noch eine atomare Read-and-clear-Operation. Der Rückkanal von `ClearIrq` ist deshalb kein zweiter Nachweis.

Unter dem Operationsmutex sichert `lr11xx_irq_get()` die beobachteten Bits vor dem Löschen. Die Maske enthält die gelesenen Bits sowie `CMD_ERROR` für die im gepinnten Treiber dokumentierte Firmware-Eigenheit. `CMD_ERROR` belegt keinen Paketempfang. `HEADER_VALID` kann quittiert werden, während das später eintreffende `RX_DONE` gesetzt bleibt. Weitere Null-Reads und DIO-Low schließen den Durchlauf ab. Eine neue Flanke nach dem Low-Sample weckt den Executor erneut. Empfänger mit einem Paket pro Chipoperation und geprüfter Rückkehr nach Standby verhindern, dass zwei Abschlüsse in demselben `RX_DONE`-Bit zusammenfallen. Der gemeinsame RX-Pfad startet nach der Paketbearbeitung den nächsten Empfang.

Lese- oder Clear-Fehler, reservierte Felder, Reset, ein beobachteter doppelter Abschluss und eine nach fünf Durchläufen weiterhin unklare IRQ-Lage ergeben einen Fehler statt eines IRQ-Erfolgs. Der Treiber hält die im Durchlauf bereits gelesenen Bits in `last_irq_raw`, sperrt RX/CAD und meldet `IRQ_DROPPED` mit Operation `RX`, Token 0 und Fehlercode in der begrenzten Radiodiagnose. Ein Lesezugriffsfehler quittiert die noch anstehenden Bits nicht. Die explizite Wiederherstellung darf nach bestätigtem Standby den alten IRQ-Zustand verwerfen. Für CAD bleibt die chipgebundene DIO-/Token-Auswertung mit gesicherter Evidenz vor der Fence zuständig.

Die synthetischen Tests belegen Ablauf und Masken. Die reale LR1110-SPI-/BUSY-/DIO-Reihenfolge, der RX-Rearm-Abstand sowie RX-/CAD-only bleiben bis zur unabhängigen Nachprüfung und separaten Geräteabnahme offen.
