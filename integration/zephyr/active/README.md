# SX1262 und LR1110 – Offline-Adapter

Der Adapter baut ausschließlich für Zephyrs POSIX-Architektur und ist im Test für `native_sim/native/64` verdrahtet. Die Companion-Kandidaten verwenden weiter den gesperrten Gerätepfad.

| Datei | Aufgabe |
| --- | --- |
| `adapter.c` | Gemeinsamer Manager-Treiber im Modell. Besitz, CAD-Grenzen, DIO-Capture, Zeitstempel, Beweisübernahme, Stopp und Freigabe. |
| `chip_spi.c` | Chipbefehle und Antwortformate für CAD-only, Standby, DIO-Maske, IRQ und Modus. LR1110 verarbeitet das gelesene Resetfeld. |
| `irq_snapshot.c` | Dekodierung der IRQ-Wörter aus `d2038b5`. Der Hosttest prüft 22 synthetische Registerzustände. |
| `../tests/test_chip_adapter.c` | Synthetisches SPI/DIO-Modell mit eigenen Antwortbytes und kontrolliertem RF-Handoff. Beide Chips durchlaufen dieselben Manager-Szenarien. |

SPI und Konfiguration liegen beim Executor. Ein Testtimer kann in der Zephyr-ISR eine DIO-Flanke auch während einer laufenden Standby-Transaktion einspielen. Der Capture-Datensatz behält den ISR-Zeitpunkt und die getrennt gelieferte synthetische RF-Endzeit. Eine verzögerte Statusabfrage im Executor ersetzt keines dieser beiden Felder. Bei ausbleibender Flanke weckt der Zephyr-Timer den Executor strikt nach der inklusiven TX-IRQ-Grenze.

Die simulierte unmittelbar wirksame TX-Übergabe ist Teil des Testmodells. Sie erteilt keine Gerätefreigabe für physische Startlatenz, Funkruhe, RF-Ende oder ein aktives `cad.ceiling`. [ADR](../../../docs/adr/0008-phase2-adapter-offline.md) · [Prüfbefehle und Hardwareabnahme](../../../docs/TEST_STRATEGY.md#offline-abnahme-der-aktiven-adapter)
